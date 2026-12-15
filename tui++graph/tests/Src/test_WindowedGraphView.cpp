#include <tui++/ScrollBar.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphView.h>
#include <tui++/graph/WindowedGraphView.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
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

void test_WindowedGraphView() {
	std::fprintf(
		stderr,
		"test_WindowedGraphView: scrollable viewport and scroll bars\n");
	auto graph = Graph{true};
	for (auto i = 0; i < 10; ++i) {
		graph.add_node("node-" + std::to_string(i),
					   "node-" + std::to_string(i));
	}
	for (auto i = 0; i < 9; ++i) {
		graph.add_edge(std::size_t(i), std::size_t(i + 1), "next");
	}
	auto options = LayoutOptions{};
	options.max_node_label_width = 10;
	options.max_edge_label_width = 4;

	auto view = make_component<WindowedGraphView>();
	view->set_graph(std::move(graph), options);
	view->set_bounds(0, 0, 40, 12);
	view->validate();

	CHECK(view->get_map_size().height > 12);
	CHECK(view->get_vertical_scroll_bar()->is_visible());
	CHECK(not view->get_horizontal_scroll_bar()->is_visible());
	CHECK((view->get_viewport_size() == Dimension{39, 12}));
	CHECK((view->get_origin() == Point{0, 0}));
	CHECK((view->get_vertical_scroll_bar()->get_value() == 0));

	view->pan_by(0, 10);
	CHECK((view->get_origin() == Point{0, 10}));
	CHECK((view->get_vertical_scroll_bar()->get_value() == 10));
	CHECK(view->scene_node_index(9) == std::nullopt);

	view->get_vertical_scroll_bar()->set_value(20);
	CHECK((view->get_origin() == Point{0, 20}));

	CHECK(view->center_on_node(9));
	CHECK(view->get_origin().y > 20);
	auto const last_scene = view->scene_node_index(9);
	CHECK(last_scene.has_value());
	CHECK((view->graph_node_at(*last_scene) == std::size_t{9}));

	view->set_graph_highlight(GraphHighlight{{9}, {}});
	CHECK(view->get_view()->is_node_highlighted(*last_scene));
	CHECK((view->get_graph_highlight().nodes == std::vector<std::size_t>{9}));

	view->pan_by(0, -2);
	auto const panned_scene = view->scene_node_index(9);
	CHECK(panned_scene.has_value());
	CHECK(view->get_view()->is_node_highlighted(*panned_scene));

	CHECK(view->center_on_edge(0));
	CHECK(view->scene_node_index(0).has_value());
	CHECK(view->scene_node_index(1).has_value());

	view->clear_graph_highlight();
	CHECK(not view->get_view()->has_selection());
	CHECK(view->get_view()->get_highlight().empty());

	auto right_options = view->get_options();
	right_options.flow = FlowDirection::RIGHT;
	view->set_options(right_options);
	view->validate();
	CHECK(view->get_map_size().width > view->get_map_size().height);
	CHECK(view->get_horizontal_scroll_bar()->is_visible());

	view->set_bounds(0, 0, 200, 100);
	view->validate();
	CHECK(not view->get_vertical_scroll_bar()->is_visible());
	CHECK(not view->get_horizontal_scroll_bar()->is_visible());
	CHECK((view->get_origin() == Point{0, 0}));
}
