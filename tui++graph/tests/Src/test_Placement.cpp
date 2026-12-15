#include <tui++/graph/GraphPlacement.h>
#include <tui++/graph/LayeredLayout.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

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

bool same_placement_boxes(GraphPlacement const &placement,
						  GraphScene const &scene) {
	if (placement.nodes.size() != scene.nodes.size()) {
		return false;
	}
	for (auto i = std::size_t{0}; i < placement.nodes.size(); ++i) {
		if (not(placement.nodes[i] == scene.nodes[i].bounds)) {
			return false;
		}
	}
	return true;
}

bool same_placement(GraphPlacement const &a, GraphPlacement const &b) {
	if (not(a.size == b.size) or a.nodes.size() != b.nodes.size() or
		a.ranks.size() != b.ranks.size()) {
		return false;
	}
	for (auto i = std::size_t{0}; i < a.nodes.size(); ++i) {
		if (not(a.nodes[i] == b.nodes[i])) {
			return false;
		}
	}
	return a.ranks == b.ranks;
}

Dimension placement_canvas(GraphPlacement const &placement) {
	auto max_right = 0;
	auto max_bottom = 0;
	for (auto const &box : placement.nodes) {
		max_right = std::max(max_right, box.right());
		max_bottom = std::max(max_bottom, box.bottom());
	}
	return {max_right + 2, max_bottom + 2};
}

} // namespace

void test_Placement() {
	std::fprintf(stderr, "test_Placement: placement-only layered layout\n");
	auto layout = LayeredLayout{};
	auto graph = Graph{true};
	auto a = graph.add_node("a", "alpha");
	auto b = graph.add_node("b", "beta");
	auto c = graph.add_node("c", "gamma");
	graph.add_edge(a, b, "first");
	graph.add_edge(a, c, "second");

	auto const options = LayoutOptions{};
	auto const placement = layout.place(graph, options);
	auto const scene = layout.layout(graph, options);
	CHECK(placement.nodes.size() == graph.get_nodes().size());
	CHECK(placement.ranks.size() == graph.get_nodes().size());
	CHECK(same_placement_boxes(placement, scene));
	CHECK((placement.size == placement_canvas(placement)));
	CHECK(placement.ranks[a] < placement.ranks[b]);
	CHECK(placement.ranks[a] < placement.ranks[c]);
	CHECK(same_placement(placement, layout.place(graph, options)));

	// Label caps and spacing options feed the same placement as layout().
	auto capped = LayoutOptions{};
	capped.max_node_label_width = 4;
	capped.max_edge_label_width = 3;
	capped.node_hpad = 2;
	capped.node_spacing = 3;
	capped.layer_spacing = 4;
	capped.rounded_nodes = true;
	capped.rounded_edges = true;
	auto const capped_placement = layout.place(graph, capped);
	auto const capped_scene = layout.layout(graph, capped);
	CHECK(same_placement_boxes(capped_placement, capped_scene));
	CHECK((capped_placement.size == placement_canvas(capped_placement)));
	CHECK((capped_placement.nodes[a].width == 4 + 2 * capped.node_hpad + 2));
	CHECK(graph_node_label_truncated(capped_scene.nodes[a]));

	// Right flow keeps the same placement-to-scene box contract.
	auto right_options = LayoutOptions{};
	right_options.flow = FlowDirection::RIGHT;
	auto const right_placement = layout.place(graph, right_options);
	auto const right_scene = layout.layout(graph, right_options);
	CHECK(same_placement_boxes(right_placement, right_scene));
	CHECK((right_placement.size == placement_canvas(right_placement)));
	CHECK(right_placement.nodes[a].right() < right_placement.nodes[b].x);

	// Cycles, self-loops and disconnected components.
	auto cyclic = Graph{true};
	auto x = cyclic.add_node("x", "x");
	auto y = cyclic.add_node("y", "y");
	auto s = cyclic.add_node("s", "self label");
	auto p = cyclic.add_node("p", "part one");
	auto q = cyclic.add_node("q", "part two");
	cyclic.add_edge(x, y);
	cyclic.add_edge(y, x);
	cyclic.add_edge(s, s);
	cyclic.add_edge(p, q);
	auto cyclic_options = LayoutOptions{};
	cyclic_options.max_node_label_width = 5;
	auto const cyclic_placement = layout.place(cyclic, cyclic_options);
	auto const cyclic_scene = layout.layout(cyclic, cyclic_options);
	CHECK(cyclic_placement.nodes.size() == 5);
	CHECK(cyclic_placement.ranks.size() == 5);
	CHECK(same_placement_boxes(cyclic_placement, cyclic_scene));
	CHECK((cyclic_placement.size == placement_canvas(cyclic_placement)));
	CHECK(cyclic_scene.edges.size() == 4);

	// Undirected graphs follow the same placement contract.
	auto undirected = Graph{false};
	auto u = undirected.add_node("u", "u");
	auto v = undirected.add_node("v", "v");
	auto w = undirected.add_node("w", "w");
	undirected.add_edge(u, v);
	undirected.add_edge(v, w);
	auto const undirected_placement = layout.place(undirected, options);
	auto const undirected_scene = layout.layout(undirected, options);
	CHECK(same_placement_boxes(undirected_placement, undirected_scene));
	CHECK(
		(undirected_placement.size == placement_canvas(undirected_placement)));

	// An empty graph keeps the existing empty-scene result.
	auto empty_graph = Graph{true};
	auto const empty_placement = layout.place(empty_graph, options);
	auto const empty_scene = layout.layout(empty_graph, options);
	CHECK(empty_placement.nodes.empty());
	CHECK(empty_placement.ranks.empty());
	CHECK((empty_placement.size == Dimension{0, 0}));
	CHECK(empty_scene.nodes.empty());
	CHECK((empty_scene.size == Dimension{0, 0}));
}
