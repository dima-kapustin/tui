#include <tui++/graph/LayeredLayout.h>
#include <tui++/graph/WindowedLayout.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace tui;
using namespace tui::graph;

#define CHECK(cond)                                                            \
	do {                                                                       \
		if (not(cond)) {                                                       \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,       \
						 #cond);                                               \
			std::abort();                                                      \
		}                                                                      \
	} while (0)

namespace {

bool orthogonal(std::vector<Point> const &points) {
	if (points.size() < 2) {
		return false;
	}
	for (auto i = std::size_t{1}; i < points.size(); ++i) {
		if (points[i - 1].x != points[i].x and points[i - 1].y != points[i].y) {
			return false;
		}
	}
	return true;
}

bool inside(std::vector<Point> const &points, Dimension size) {
	for (auto const &point : points) {
		if (point.x < 0 or point.y < 0 or point.x >= size.width or
			point.y >= size.height) {
			return false;
		}
	}
	return true;
}

bool valid_mappings(WindowedScene const &windowed, Graph const &graph) {
	if (windowed.node_indices.size() != windowed.scene.nodes.size() or
		windowed.edge_indices.size() != windowed.scene.edges.size()) {
		return false;
	}
	for (auto index : windowed.node_indices) {
		if (index >= graph.get_nodes().size()) {
			return false;
		}
	}
	for (auto index : windowed.edge_indices) {
		if (index >= graph.get_edges().size()) {
			return false;
		}
	}
	return true;
}

bool routes_orthogonal_inside(WindowedScene const &windowed) {
	for (auto const &edge : windowed.scene.edges) {
		if (not orthogonal(edge.points) or
			not inside(edge.points, windowed.scene.size)) {
			return false;
		}
	}
	return true;
}

} // namespace

void test_WindowedLayout() {
	std::fprintf(stderr, "test_WindowedLayout: viewport-sized scenes\n");
	auto layout = LayeredLayout{};
	auto windowed = WindowedLayout{};

	// A three-node chain: the middle node is the only node in the viewport, the
	// incoming edge's target port is visible, and the outgoing edge's target is
	// outside the viewport.
	auto chain = Graph{true};
	auto a = chain.add_node("a", "alpha");
	auto b = chain.add_node("b", "beta");
	auto c = chain.add_node("c", "gamma");
	chain.add_edge(a, b, "ab");
	chain.add_edge(b, c, "bc");
	auto const options = LayoutOptions{};
	auto const chain_placement = layout.place(chain, options);
	auto const b_box = chain_placement.nodes[b];
	auto const middle_viewport =
		Rectangle{b_box.x - 2, b_box.y - 2, b_box.width + 4, 7};
	auto const middle =
		windowed.layout(chain, chain_placement, options, middle_viewport);
	CHECK((middle.scene.size ==
		   Dimension{middle_viewport.width, middle_viewport.height}));
	CHECK(valid_mappings(middle, chain));
	CHECK(middle.scene.nodes.size() == 1);
	CHECK(middle.node_indices.size() == 1);
	CHECK(middle.node_indices[0] == b);
	CHECK((middle.scene.nodes[0].bounds.x == b_box.x - middle_viewport.x));
	CHECK((middle.scene.nodes[0].bounds.y == b_box.y - middle_viewport.y));
	CHECK((middle.scene.nodes[0].bounds.width == b_box.width));
	CHECK((middle.scene.nodes[0].bounds.height == b_box.height));
	CHECK(middle.scene.edges.size() == 2);
	CHECK((middle.edge_indices == std::vector<std::size_t>{0, 1}));
	CHECK(middle.scene.directed);
	CHECK(not middle.scene.edges[0].source_node.has_value());
	CHECK((middle.scene.edges[0].target_node == std::size_t{0}));
	CHECK((middle.scene.edges[1].source_node == std::size_t{0}));
	CHECK(not middle.scene.edges[1].target_node.has_value());
	CHECK(routes_orthogonal_inside(middle));
	CHECK((middle.scene.edges[0].head == GraphEdgeHead::ARROW));
	CHECK(middle.scene.edges[0].points.front().y == 0);
	CHECK((middle.scene.edges[1].head == GraphEdgeHead::NONE));
	for (auto const &edge : middle.scene.edges) {
		CHECK(edge.label_max_width == options.max_edge_label_width);
	}

	// Off-screen nodes and edges are excluded.
	auto const a_box = chain_placement.nodes[a];
	auto const only_a_viewport =
		Rectangle{a_box.x - 1, a_box.y, a_box.width + 2, a_box.height};
	auto const only_a =
		windowed.layout(chain, chain_placement, options, only_a_viewport);
	CHECK((only_a.scene.size ==
		   Dimension{only_a_viewport.width, only_a_viewport.height}));
	CHECK(valid_mappings(only_a, chain));
	CHECK(only_a.scene.nodes.size() == 1);
	CHECK(only_a.node_indices[0] == a);
	CHECK(only_a.scene.edges.empty());
	CHECK(only_a.edge_indices.empty());
	CHECK((only_a.scene.nodes[0].bounds.x == a_box.x - only_a_viewport.x));
	CHECK((only_a.scene.nodes[0].bounds.y == a_box.y - only_a_viewport.y));

	// Label caps reach the windowed scene; a pill that does not fit is dropped.
	auto labelled = Graph{true};
	auto l0 = labelled.add_node("l0", "long node label");
	auto l1 = labelled.add_node("l1", "beta");
	labelled.add_edge(l0, l1, "long edge label");
	auto labelled_options = LayoutOptions{};
	labelled_options.max_node_label_width = 4;
	labelled_options.max_edge_label_width = 3;
	auto const labelled_placement = layout.place(labelled, labelled_options);
	auto const full_viewport = Rectangle{0, 0, 20, 20};
	auto const labelled_window = windowed.layout(
		labelled, labelled_placement, labelled_options, full_viewport);
	CHECK(labelled_window.scene.nodes.size() == 2);
	CHECK(labelled_window.node_indices == (std::vector<std::size_t>{l0, l1}));
	CHECK((labelled_window.scene.nodes[0].label == "long node label"));
	CHECK(labelled_window.scene.nodes[0].label_max_width == 4);
	CHECK(graph_node_label_truncated(labelled_window.scene.nodes[0]));
	CHECK(labelled_window.scene.edges.size() == 1);
	CHECK((labelled_window.scene.edges[0].label == "long edge label"));
	CHECK(labelled_window.scene.edges[0].label_max_width == 3);
	CHECK((labelled_window.scene.edges[0].source_node == std::size_t{0}));
	CHECK((labelled_window.scene.edges[0].target_node == std::size_t{1}));
	auto const centre_x = labelled_placement.nodes[l0].x +
						  labelled_placement.nodes[l0].width / 2;
	auto const tight_viewport = Rectangle{centre_x - 2, 5, 4, 3};
	auto const tight_window = windowed.layout(labelled, labelled_placement,
											  labelled_options, tight_viewport);
	CHECK((tight_window.scene.size == Dimension{4, 3}));
	CHECK(tight_window.scene.nodes.empty());
	CHECK(tight_window.scene.edges.size() == 1);
	CHECK(tight_window.scene.edges[0].label.empty());
	CHECK(tight_window.scene.edges[0].label_max_width == 3);
	CHECK(routes_orthogonal_inside(tight_window));

	// Cycles, self-loops and disconnected components in a full-map viewport.
	auto cyclic = Graph{true};
	auto x = cyclic.add_node("x", "x");
	auto y = cyclic.add_node("y", "y");
	auto s = cyclic.add_node("s", "self");
	auto p = cyclic.add_node("p", "part one");
	auto q = cyclic.add_node("q", "part two");
	cyclic.add_edge(x, y);
	cyclic.add_edge(y, x);
	cyclic.add_edge(s, s);
	cyclic.add_edge(p, q);
	auto cyclic_options = LayoutOptions{};
	cyclic_options.max_node_label_width = 5;
	cyclic_options.max_edge_label_width = 4;
	auto const cyclic_placement = layout.place(cyclic, cyclic_options);
	auto const cyclic_viewport = Rectangle{0, 0, cyclic_placement.size.width,
										   cyclic_placement.size.height};
	auto const cyclic_window = windowed.layout(cyclic, cyclic_placement,
											   cyclic_options, cyclic_viewport);
	CHECK(valid_mappings(cyclic_window, cyclic));
	CHECK(cyclic_window.scene.nodes.size() == cyclic.get_nodes().size());
	CHECK(cyclic_window.scene.edges.size() == cyclic.get_edges().size());
	CHECK(routes_orthogonal_inside(cyclic_window));
	for (auto const &node : cyclic_window.scene.nodes) {
		CHECK(node.label_max_width == 5);
	}
	for (auto const &edge : cyclic_window.scene.edges) {
		CHECK(edge.label_max_width == 4);
	}

	// A synthetic large graph: placement and a small window stay bounded.
	constexpr int layer_count = 60;
	constexpr int layer_width = 50;
	auto large = Graph{true};
	for (auto layer = 0; layer < layer_count; ++layer) {
		for (auto column = 0; column < layer_width; ++column) {
			large.add_node(
				"node-" + std::to_string(layer * layer_width + column), "node");
		}
	}
	for (auto layer = 1; layer < layer_count; ++layer) {
		for (auto column = 0; column < layer_width; ++column) {
			auto const from = std::size_t((layer - 1) * layer_width + column);
			auto const to = std::size_t(layer * layer_width + column);
			large.add_edge(from, to);
			if (column + 1 < layer_width) {
				large.add_edge(
					from, std::size_t((layer - 1) * layer_width + column + 1));
			}
		}
	}
	CHECK(large.get_nodes().size() == std::size_t(layer_count * layer_width));
	CHECK(large.get_edges().size() > 5000);
	auto large_options = LayoutOptions{};
	large_options.max_node_label_width = 4;
	large_options.max_edge_label_width = 4;
	auto const large_placement = layout.place(large, large_options);
	CHECK(large_placement.nodes.size() == large.get_nodes().size());
	CHECK(large_placement.ranks.size() == large.get_nodes().size());
	auto const anchor = large_placement.nodes[large_placement.nodes.size() / 2];
	auto const large_viewport = Rectangle{std::max(0, anchor.x - 10),
										  std::max(0, anchor.y - 6), 30, 16};
	auto const large_window =
		windowed.layout(large, large_placement, large_options, large_viewport);
	CHECK((large_window.scene.size == Dimension{30, 16}));
	CHECK(valid_mappings(large_window, large));
	CHECK(not large_window.scene.nodes.empty());
	CHECK(large_window.scene.nodes.size() < large.get_nodes().size());
	CHECK(large_window.scene.edges.size() < large.get_edges().size());
	CHECK(routes_orthogonal_inside(large_window));
	for (auto i = std::size_t{0}; i < large_window.scene.nodes.size(); ++i) {
		auto const original = large_window.node_indices[i];
		auto const &box = large_placement.nodes[original];
		auto const &bounds = large_window.scene.nodes[i].bounds;
		CHECK((bounds.x + large_viewport.x == box.x));
		CHECK((bounds.y + large_viewport.y == box.y));
		CHECK((bounds.width == box.width));
		CHECK((bounds.height == box.height));
	}

	// A cluster box that intersects the viewport comes along translated; one
	// that lies outside the window is dropped.
	auto grouped = Graph{true};
	auto g0 = grouped.add_node("g0", "one");
	auto g1 = grouped.add_node("g1", "two");
	grouped.add_edge(g0, g1);
	auto group = grouped.add_cluster("group", "Group");
	grouped.get_clusters()[group].nodes = {g0, g1};
	auto const grouped_placement = layout.place(grouped, options);
	CHECK(grouped_placement.clusters.size() == 1);
	auto const &cluster_box = grouped_placement.clusters[0].bounds;
	auto const cluster_viewport =
		Rectangle{cluster_box.x, cluster_box.y, cluster_box.width,
				  cluster_box.height};
	auto const cluster_window =
		windowed.layout(grouped, grouped_placement, options, cluster_viewport);
	CHECK(cluster_window.scene.clusters.size() == 1);
	CHECK((cluster_window.scene.clusters[0].label == "Group"));
	CHECK((cluster_window.scene.clusters[0].bounds.x == 0));
	CHECK((cluster_window.scene.clusters[0].bounds.y == 0));
	CHECK((cluster_window.scene.clusters[0].bounds.width == cluster_box.width));
	CHECK(
		(cluster_window.scene.clusters[0].bounds.height == cluster_box.height));
	auto const far_viewport =
		Rectangle{cluster_box.x + cluster_box.width + 20,
				  cluster_box.y + cluster_box.height + 20, 4, 4};
	auto const far_window =
		windowed.layout(grouped, grouped_placement, options, far_viewport);
	CHECK(far_window.scene.clusters.empty());
}
