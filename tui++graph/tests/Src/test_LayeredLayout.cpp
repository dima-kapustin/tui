#include <tui++/graph/GraphScene.h>
#include <tui++/graph/LayeredLayout.h>

#include <cstdio>
#include <cstdlib>

using namespace tui;
using namespace tui::graph;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {


bool same_scene(GraphScene const &a, GraphScene const &b) {
  if (not(a.size == b.size) or a.nodes.size() != b.nodes.size() or a.edges.size() != b.edges.size()) {
    return false;
  }
  for (auto i = std::size_t { 0 }; i < a.nodes.size(); ++i) {
    if (not(a.nodes[i].bounds == b.nodes[i].bounds) or a.nodes[i].label != b.nodes[i].label) {
      return false;
    }
  }
  for (auto i = std::size_t { 0 }; i < a.edges.size(); ++i) {
    if (a.edges[i].points != b.edges[i].points or not(a.edges[i].label_position == b.edges[i].label_position)) {
      return false;
    }
  }
  return true;
}

}

void test_LayeredLayout() {
  std::fprintf(stderr, "test_LayeredLayout: layered placement and routing\n");
  auto graph = Graph { true };
  auto a = graph.add_node("a", "alpha");
  auto b = graph.add_node("b", "beta");
  auto c = graph.add_node("c", "gamma");
  graph.add_edge(a, b, "first");
  graph.add_edge(a, c, "second");

  auto layout = LayeredLayout { };
  auto options = LayoutOptions { };
  auto scene = layout.layout(graph, options);
  CHECK(scene.nodes.size() == 3);
  CHECK(scene.edges.size() == 2);
  CHECK(scene.directed);
  CHECK(not scene.size.empty());
  CHECK(scene.nodes[0].bounds.bottom() < scene.nodes[1].bounds.y);
  CHECK((scene.nodes[1].bounds.y == scene.nodes[2].bounds.y));
  CHECK(scene.nodes[1].bounds.x < scene.nodes[2].bounds.x);
  CHECK((scene.nodes[1].bounds & scene.nodes[2].bounds).empty());
  for (auto const &edge : scene.edges) {
    CHECK(edge.points.size() >= 2);
    CHECK((edge.head == GraphEdgeHead::ARROW));
    CHECK((edge.tail == GraphEdgeHead::NONE));
    CHECK((edge.line == GraphEdgeLine::SOLID));
    CHECK(edge.color.has_value());
    CHECK(not graph_edge_label_truncated(edge));
  }
  CHECK((scene.edges[0].source_node == a));
  CHECK((scene.edges[0].target_node == b));
  CHECK((scene.edges[1].source_node == a));
  CHECK((scene.edges[1].target_node == c));
  // A labeled edge routes through its label dummy: source, label point, target.
  CHECK((scene.edges[0].points.size() == 3));
  CHECK((scene.edges[0].points.front().y == scene.nodes[0].bounds.bottom()));
  CHECK((scene.edges[0].points.back().y == scene.nodes[1].bounds.y));
  CHECK((scene.edges[0].points[1].y > scene.nodes[0].bounds.bottom()));
  CHECK((scene.edges[0].points[1].y < scene.nodes[1].bounds.y));
  CHECK((scene.edges[0].color == scene.nodes[0].border_color));
  CHECK(same_scene(scene, layout.layout(graph, options)));

  // Label caps shorten node and edge labels while the full text stays in the
  // scene for the hover overlay.
  auto capped = LayoutOptions { };
  capped.max_node_label_width = 4;
  capped.max_edge_label_width = 3;
  capped.rounded_nodes = true;
  capped.rounded_edges = true;
  capped.curved_edges = true;
  auto capped_scene = layout.layout(graph, capped);
  auto const &node = capped_scene.nodes[0];
  CHECK((node.label == "alpha"));
  CHECK((node.label_max_width == 4));
  CHECK(graph_node_label_truncated(node));
  CHECK((elide_label(node.label, 4).text == "alp"));
  CHECK((node.bounds.width == 4 + 2 * capped.node_hpad + 2));
  CHECK((node.shape == GraphNodeShape::ROUNDED));
  CHECK(graph_node_expanded_bounds(node).width > node.bounds.width);
  auto const &edge = capped_scene.edges[0];
  CHECK((edge.label == "first"));
  CHECK((edge.label_max_width == 3));
  CHECK(graph_edge_label_truncated(edge));
  CHECK((graph_edge_label_bounds(edge).width == 3 + 2 * GRAPH_EDGE_LABEL_PADDING));
  CHECK(graph_edge_label_expanded_bounds(edge).width > graph_edge_label_bounds(edge).width);
  CHECK(edge.rounded);
  CHECK(edge.curved);
  CHECK(not edge.label_position.x == 0);

  // A per-node shape overrides the global node shape.
  auto override_graph = Graph { true };
  auto p = override_graph.add_node("p", "p");
  auto q = override_graph.add_node("q", "q");
  override_graph.get_nodes()[q].shape = NodeShape::ROUNDED;
  auto override_scene = layout.layout(override_graph, LayoutOptions { });
  CHECK((override_scene.nodes[p].shape == GraphNodeShape::SQUARE));
  CHECK((override_scene.nodes[q].shape == GraphNodeShape::ROUNDED));

  // Clearing the per-node shape falls back to the global node shape.
  override_graph.get_nodes()[q].shape.reset();
  auto cleared_options = LayoutOptions { };
  cleared_options.rounded_nodes = true;
  auto cleared_scene = layout.layout(override_graph, cleared_options);
  CHECK((cleared_scene.nodes[p].shape == GraphNodeShape::ROUNDED));
  CHECK((cleared_scene.nodes[q].shape == GraphNodeShape::ROUNDED));

  // Cycles and self-loops still produce complete routes.
  auto cyclic = Graph { true };
  auto x = cyclic.add_node("x", "x");
  auto y = cyclic.add_node("y", "y");
  cyclic.add_edge(x, y);
  cyclic.add_edge(y, x);
  cyclic.add_edge(x, x);
  auto cyclic_scene = layout.layout(cyclic, LayoutOptions { });
  CHECK(cyclic_scene.edges.size() == 3);
  CHECK((cyclic_scene.edges[2].source_node == x));
  CHECK((cyclic_scene.edges[2].target_node == x));
  for (auto const &edge : cyclic_scene.edges) {
    CHECK(edge.points.size() >= 2);
  }
  CHECK((cyclic_scene.edges[2].points.size() >= 5));

  // Right flow puts later ranks to the right.
  auto right_options = LayoutOptions { };
  right_options.flow = FlowDirection::RIGHT;
  auto right_scene = layout.layout(graph, right_options);
  CHECK(right_scene.nodes[0].bounds.right() < right_scene.nodes[1].bounds.x);
  for (auto const &edge : right_scene.edges) {
    CHECK(edge.points.size() >= 2);
  }

  // An explicit edge color overrides the source/target mode.
  auto colored = graph;
  colored.get_edges()[0].color = Color{ 10, 20, 30 };
  auto colored_scene = layout.layout(colored, LayoutOptions{ });
  CHECK((colored_scene.edges[0].color == Color{ 10, 20, 30 }));

  // Edge color mode none leaves the edge to the theme default.
  auto none_options = LayoutOptions { };
  none_options.edge_color = EdgeColorMode::NONE;
  auto none_scene = layout.layout(graph, none_options);
  CHECK(not none_scene.edges[0].color.has_value());

  auto empty_scene = layout.layout(Graph { true }, LayoutOptions { });
  CHECK(empty_scene.nodes.empty());

  // Shapes, end markers and line styles travel from the model to the scene.
  auto styled = Graph { true };
  auto s = styled.add_node("s", "s");
  auto t = styled.add_node("t", "t");
  styled.get_nodes()[s].shape = NodeShape::DIAMOND;
  auto styled_edge = styled.add_edge(s, t, "dashed");
  styled.get_edges()[styled_edge].head = GraphEdgeHead::CIRCLE;
  styled.get_edges()[styled_edge].tail = GraphEdgeHead::CROSS;
  styled.get_edges()[styled_edge].line = GraphEdgeLine::DASHED;
  auto styled_scene = layout.layout(styled, LayoutOptions { });
  CHECK((styled_scene.nodes[0].shape == GraphNodeShape::DIAMOND));
  CHECK((styled_scene.edges[0].head == GraphEdgeHead::CIRCLE));
  CHECK((styled_scene.edges[0].tail == GraphEdgeHead::CROSS));
  CHECK((styled_scene.edges[0].line == GraphEdgeLine::DASHED));

  // A circle box is two cells wide per row so the pixel shape stays round.
  auto round = Graph { true };
  auto round_node = round.add_node("again", "Again");
  round.get_nodes()[round_node].shape = NodeShape::CIRCLE;
  auto round_scene = layout.layout(round, LayoutOptions { });
  CHECK((round_scene.nodes[0].shape == GraphNodeShape::CIRCLE));
  CHECK((round_scene.nodes[0].bounds.width == 2 * round_scene.nodes[0].bounds.height));

  // A cluster encloses its member boxes and a nested cluster encloses theirs
  // without overlapping its sibling nodes.
  auto contains_box = [](Rectangle const &outer, Rectangle const &inner) {
    return inner.x >= outer.x and inner.y >= outer.y and inner.right() <= outer.right() and
           inner.bottom() <= outer.bottom();
  };
  auto grouped = Graph { true };
  auto g1 = grouped.add_node("g1", "one");
  auto g2 = grouped.add_node("g2", "two");
  auto outside = grouped.add_node("outside", "out");
  auto inner = grouped.add_cluster("inner", "Inner");
  auto outer = grouped.add_cluster("outer", "Outer");
  auto empty = grouped.add_cluster("empty", "Empty");
  (void)empty;
  grouped.get_clusters()[inner].nodes = { g1, g2 };
  grouped.get_clusters()[outer].nodes = { g1, g2, outside };
  grouped.add_edge(g1, g2);
  grouped.add_edge(g2, outside);
  auto grouped_scene = layout.layout(grouped, LayoutOptions { });
  CHECK(grouped_scene.clusters.size() == 2);
  CHECK((grouped_scene.clusters[0].label == "Inner"));
  CHECK((grouped_scene.clusters[1].label == "Outer"));
  auto const &inner_box = grouped_scene.clusters[0].bounds;
  auto const &outer_box = grouped_scene.clusters[1].bounds;
  CHECK(contains_box(inner_box, grouped_scene.nodes[g1].bounds));
  CHECK(contains_box(inner_box, grouped_scene.nodes[g2].bounds));
  CHECK(contains_box(outer_box, inner_box));
  	CHECK(contains_box(outer_box, grouped_scene.nodes[outside].bounds));
  CHECK((inner_box & grouped_scene.nodes[outside].bounds).empty());
  CHECK(inner_box.x >= 0 and inner_box.y >= 0);
  CHECK(outer_box.right() <= grouped_scene.size.width and outer_box.bottom() <= grouped_scene.size.height);
  // Nodes on different ranks share their layer's cross centre instead of
  // each owning a column.
  auto const center_x = [](Rectangle const &box) { return box.x + box.width / 2; };
  auto const center_y = [](Rectangle const &box) { return box.y + box.height / 2; };
  CHECK((center_x(grouped_scene.nodes[g1].bounds) == center_x(grouped_scene.nodes[g2].bounds)));
  CHECK((center_x(grouped_scene.nodes[g1].bounds) == center_x(grouped_scene.nodes[outside].bounds)));

  // The same clustering places a right-flow graph along the same rules.
  auto right_grouped = layout.layout(grouped, right_options);
  CHECK(right_grouped.clusters.size() == 2);
  CHECK(contains_box(right_grouped.clusters[0].bounds, right_grouped.nodes[g1].bounds));
  CHECK(contains_box(right_grouped.clusters[1].bounds, right_grouped.clusters[0].bounds));
  CHECK((right_grouped.clusters[0].bounds & right_grouped.nodes[outside].bounds).empty());
  CHECK((center_y(right_grouped.nodes[g1].bounds) == center_y(right_grouped.nodes[g2].bounds)));
  CHECK((center_y(right_grouped.nodes[g1].bounds) == center_y(right_grouped.nodes[outside].bounds)));

  // An edge label assigned to a cluster keeps its pill inside the cluster
  // border, because the cluster encloses the label dummy it owns.
  auto labeled_group = Graph { true };
  auto decision = labeled_group.add_node("decision", "decision");
  auto inside = labeled_group.add_node("inside", "inside");
  auto outside_node = labeled_group.add_node("outside", "outside");
  auto group = labeled_group.add_cluster("group", "Group");
  labeled_group.get_clusters()[group].nodes = { decision, inside };
  labeled_group.add_edge(decision, inside, "in");
  labeled_group.add_edge(decision, outside_node, "out");
  auto labeled_scene = layout.layout(labeled_group, LayoutOptions { });
  CHECK(labeled_scene.clusters.size() == 1);
  auto const &cluster = labeled_scene.clusters[0].bounds;
  auto const &out_edge = labeled_scene.edges[1];
  auto const pill = graph_edge_label_bounds(out_edge);
  CHECK(pill.x > cluster.x and pill.right() < cluster.right());
  CHECK(pill.y > cluster.y and pill.bottom() < cluster.bottom());
}
