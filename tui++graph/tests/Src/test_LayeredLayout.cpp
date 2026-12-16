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

bool orthogonal(std::vector<Point> const &points) {
  if (points.size() < 2) {
    return false;
  }
  for (auto i = std::size_t { 1 }; i < points.size(); ++i) {
    if (points[i - 1].x != points[i].x and points[i - 1].y != points[i].y) {
      return false;
    }
  }
  return true;
}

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
    CHECK(orthogonal(edge.points));
    CHECK(edge.arrow);
    CHECK(edge.color.has_value());
    CHECK(not graph_edge_label_truncated(edge));
  }
  CHECK((scene.edges[0].source_node == a));
  CHECK((scene.edges[0].target_node == b));
  CHECK((scene.edges[1].source_node == a));
  CHECK((scene.edges[1].target_node == c));
  CHECK((scene.edges[0].points.front().y == scene.nodes[0].bounds.bottom()));
  CHECK((scene.edges[0].points.back().y == scene.nodes[1].bounds.y - 1));
  CHECK((scene.edges[0].points[scene.edges[0].points.size() - 2].x == scene.edges[0].points.back().x));
  CHECK((scene.edges[0].points[scene.edges[0].points.size() - 2].y < scene.edges[0].points.back().y));
  CHECK((scene.edges[0].color == scene.nodes[0].border_color));
  CHECK(same_scene(scene, layout.layout(graph, options)));

  // Label caps shorten node and edge labels while the full text stays in the
  // scene for the hover overlay.
  auto capped = LayoutOptions { };
  capped.max_node_label_width = 4;
  capped.max_edge_label_width = 3;
  capped.rounded_nodes = true;
  capped.rounded_edges = true;
  auto capped_scene = layout.layout(graph, capped);
  auto const &node = capped_scene.nodes[0];
  CHECK((node.label == "alpha"));
  CHECK((node.label_max_width == 4));
  CHECK(graph_node_label_truncated(node));
  CHECK((elide_label(node.label, 4).text == "alp"));
  CHECK((node.bounds.width == 4 + 2 * capped.node_hpad + 2));
  CHECK(node.rounded);
  CHECK(graph_node_expanded_bounds(node).width > node.bounds.width);
  auto const &edge = capped_scene.edges[0];
  CHECK((edge.label == "first"));
  CHECK((edge.label_max_width == 3));
  CHECK(graph_edge_label_truncated(edge));
  CHECK((graph_edge_label_bounds(edge).width == 3 + 2 * GRAPH_EDGE_LABEL_PADDING));
  CHECK(graph_edge_label_expanded_bounds(edge).width > graph_edge_label_bounds(edge).width);
  CHECK(edge.rounded);
  CHECK(not edge.label_position.x == 0);

  // A per-node shape overrides the global node shape.
  auto override_graph = Graph { true };
  auto p = override_graph.add_node("p", "p");
  auto q = override_graph.add_node("q", "q");
  override_graph.get_nodes()[q].shape = NodeShape::ROUNDED;
  auto override_scene = layout.layout(override_graph, LayoutOptions { });
  CHECK(not override_scene.nodes[p].rounded);
  CHECK(override_scene.nodes[q].rounded);

  // Clearing the per-node shape falls back to the global node shape.
  override_graph.get_nodes()[q].shape.reset();
  auto cleared_options = LayoutOptions { };
  cleared_options.rounded_nodes = true;
  auto cleared_scene = layout.layout(override_graph, cleared_options);
  CHECK(cleared_scene.nodes[p].rounded);
  CHECK(cleared_scene.nodes[q].rounded);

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
    CHECK(orthogonal(edge.points));
    CHECK(edge.points.size() >= 2);
  }
  CHECK((cyclic_scene.edges[2].points.size() >= 5));

  // Right flow puts later ranks to the right.
  auto right_options = LayoutOptions { };
  right_options.flow = FlowDirection::RIGHT;
  auto right_scene = layout.layout(graph, right_options);
  CHECK(right_scene.nodes[0].bounds.right() < right_scene.nodes[1].bounds.x);
  for (auto const &edge : right_scene.edges) {
    CHECK(orthogonal(edge.points));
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
}
