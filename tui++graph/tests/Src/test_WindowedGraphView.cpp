#include <tui++/BoundedRangeModel.h>
#include <tui++/ScrollBar.h>
#include <tui++/event/InputEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphView.h>
#include <tui++/graph/LayeredLayout.h>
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

namespace {

Graph make_chain_graph() {
	Graph graph{true};
	for (auto i = 0; i < 10; ++i) {
		graph.add_node("node-" + std::to_string(i),
					   "node-" + std::to_string(i));
	}
	for (auto i = 0; i < 9; ++i) {
		graph.add_edge(std::size_t(i), std::size_t(i + 1), "next");
	}
	return graph;
}

Graph make_layered_graph() {
	Graph graph{true};
	constexpr auto layers = 8;
	constexpr auto columns = 5;
	for (auto layer = 0; layer < layers; ++layer) {
		for (auto column = 0; column < columns; ++column) {
			graph.add_node("n-" + std::to_string(layer * columns + column),
						   "node");
		}
	}
	for (auto layer = 1; layer < layers; ++layer) {
		for (auto column = 0; column < columns; ++column) {
			auto const from = std::size_t((layer - 1) * columns + column);
			graph.add_edge(from, std::size_t(layer * columns + column));
			if (column + 1 < columns) {
				graph.add_edge(from,
							   std::size_t(layer * columns + column + 1));
			}
		}
	}
	return graph;
}

// A windowed view with a sixel-sized grid cell, so the conversion between
// grid cells and component bounds is exercised without a sixel screen.
class CellScaledWindowedGraphView final : public WindowedGraphView {
public:
	explicit CellScaledWindowedGraphView(Dimension cell) : cell(cell) {}

protected:
	Dimension get_cell_size() const override { return this->cell; }

private:
	Dimension cell;
};


} // namespace

void test_WindowedGraphView() {
	std::fprintf(
		stderr,
		"test_WindowedGraphView: scrollable viewport and scroll bars\n");
	auto options = LayoutOptions{};
	options.max_node_label_width = 10;
	options.max_edge_label_width = 4;

	auto view = make_component<WindowedGraphView>();
	view->set_graph(make_chain_graph(), options);
	view->set_bounds(0, 0, 40, 12);
	view->validate();

	CHECK(not view->is_focusable());
	CHECK(not view->get_vertical_scroll_bar()->is_focusable());
	CHECK(not view->get_horizontal_scroll_bar()->is_focusable());
	CHECK(view->get_view()->is_focusable());
	CHECK(view->get_vertical_scroll_bar()->get_unit_increment() == 1);
	CHECK(view->get_horizontal_scroll_bar()->get_unit_increment() == 1);
	CHECK(view->get_map_size().height > 12);
	CHECK(view->get_vertical_scroll_bar()->is_visible());
	CHECK(not view->get_horizontal_scroll_bar()->is_visible());
	CHECK((view->get_viewport_size() == Dimension{39, 12}));
	CHECK((view->get_origin() == Point{0, 0}));
	CHECK(view->get_vertical_scroll_bar()->get_value() == 0);
	CHECK(view->get_vertical_scroll_bar()->get_block_increment() == 11);
	CHECK(view->get_horizontal_scroll_bar()->get_block_increment() == 38);
	CHECK(view->get_vertical_scroll_bar()->get_model()->get_extent() == 12);
	CHECK(view->get_vertical_scroll_bar()->get_model()->get_maximum() ==
		  view->get_map_size().height);

	view->pan_by(0, 10);
	CHECK((view->get_origin() == Point{0, 10}));
	CHECK(view->get_vertical_scroll_bar()->get_value() == 10);
	CHECK(view->scene_node_index(9) == std::nullopt);

	// One arrow click scrolls one grid cell, not a screen-unit glyph box.
	view->get_vertical_scroll_bar()->dispatch_event<MousePressEvent>(
		MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON,
		InputEvent::LEFT_BUTTON_DOWN, 0, 0, false);
	view->get_vertical_scroll_bar()->dispatch_event<MousePressEvent>(
		MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON,
		InputEvent::NO_MODIFIERS, 0, 0, false);
	CHECK(view->get_vertical_scroll_bar()->get_value() == 9);
	CHECK((view->get_origin() == Point{0, 9}));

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

	view->set_flow(FlowDirection::RIGHT);
	CHECK((view->get_flow() == FlowDirection::RIGHT));
	view->validate();
	CHECK(view->get_map_size().width > view->get_map_size().height);
	CHECK(view->get_horizontal_scroll_bar()->is_visible());

	view->set_bounds(0, 0, 200, 100);
	view->validate();
	CHECK(not view->get_vertical_scroll_bar()->is_visible());
	CHECK(not view->get_horizontal_scroll_bar()->is_visible());
	CHECK((view->get_origin() == Point{0, 0}));
}

void test_WindowedGraphViewUnits() {
	std::fprintf(
		stderr,
		"test_WindowedGraphViewUnits: sixel-style cell conversions\n");
	auto options = LayoutOptions{};
	options.max_node_label_width = 10;
	options.max_edge_label_width = 4;

	auto view =
		make_component<CellScaledWindowedGraphView>(Dimension{16, 32});
	view->set_graph(make_chain_graph(), options);
	view->set_bounds(0, 0, 40 * 16, 12 * 32);
	view->validate();

	CHECK((view->get_viewport_size() == Dimension{39, 12}));
	CHECK(view->get_vertical_scroll_bar()->is_visible());
	CHECK(not view->get_horizontal_scroll_bar()->is_visible());
	CHECK((view->get_view()->get_bounds() ==
		   Rectangle{0, 0, 39 * 16, 12 * 32}));
	CHECK((view->get_vertical_scroll_bar()->get_bounds() ==
		   Rectangle{39 * 16, 0, 16, 12 * 32}));
	CHECK(view->get_vertical_scroll_bar()->get_unit_increment() == 1);
	CHECK(view->get_vertical_scroll_bar()->get_block_increment() == 11);
	CHECK(view->get_vertical_scroll_bar()->get_model()->get_extent() == 12);
	CHECK(view->get_vertical_scroll_bar()->get_model()->get_maximum() ==
		  view->get_map_size().height);

	view->pan_by(0, 10);
	CHECK((view->get_origin() == Point{0, 10}));
	CHECK(view->get_vertical_scroll_bar()->get_value() == 10);
	view->get_vertical_scroll_bar()->set_value(20);
	CHECK((view->get_origin() == Point{0, 20}));

	view->set_flow(FlowDirection::RIGHT);
	view->validate();
	CHECK((view->get_viewport_size() == Dimension{40, 11}));
	CHECK(view->get_horizontal_scroll_bar()->is_visible());
	CHECK(not view->get_vertical_scroll_bar()->is_visible());
	CHECK((view->get_view()->get_bounds() ==
		   Rectangle{0, 0, 40 * 16, 11 * 32}));
	CHECK((view->get_horizontal_scroll_bar()->get_bounds() ==
		   Rectangle{0, 11 * 32, 40 * 16, 32}));
	CHECK(view->get_horizontal_scroll_bar()->get_model()->get_extent() == 40);
	CHECK(view->get_horizontal_scroll_bar()->get_unit_increment() == 1);
	CHECK(view->get_horizontal_scroll_bar()->get_block_increment() == 39);
}

void test_WindowedGraphViewCenter() {
	std::fprintf(
		stderr,
		"test_WindowedGraphViewCenter: viewport center preservation\n");
	auto view = make_component<WindowedGraphView>();
	view->set_graph(make_layered_graph());
	view->set_bounds(0, 0, 40, 12);
	view->validate();

	auto const viewport = view->get_viewport_size();
	CHECK((viewport == Dimension{39, 11}));

	auto const anchor = std::size_t{17};
	CHECK(view->center_on_node(anchor));
	auto const before = LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto const anchor_before =
		Point{before.nodes[anchor].x + before.nodes[anchor].width / 2,
			  before.nodes[anchor].y + before.nodes[anchor].height / 2};
	auto const origin_before = view->get_origin();
	CHECK((Point{origin_before.x + viewport.width / 2,
				 origin_before.y + viewport.height / 2} == anchor_before));

	view->set_flow(FlowDirection::RIGHT);
	view->validate();
	CHECK((view->get_viewport_size() == viewport));
	auto const after = LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto const anchor_after =
		Point{after.nodes[anchor].x + after.nodes[anchor].width / 2,
			  after.nodes[anchor].y + after.nodes[anchor].height / 2};
	CHECK((view->get_origin() ==
		   Point{anchor_after.x - viewport.width / 2,
				 anchor_after.y - viewport.height / 2}));

	// set_options directly keeps the anchor node at the same viewport point.
	auto next_options = view->get_options();
	next_options.layer_spacing += 2;
	auto const before_options =
		LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto const before_options_center =
		Point{before_options.nodes[anchor].x +
				  before_options.nodes[anchor].width / 2,
			  before_options.nodes[anchor].y +
				  before_options.nodes[anchor].height / 2};
	auto const before_options_origin = view->get_origin();
	CHECK((Point{before_options_origin.x + viewport.width / 2,
				 before_options_origin.y + viewport.height / 2} ==
		   before_options_center));

	view->set_options(next_options);
	view->validate();
	CHECK((view->get_viewport_size() == viewport));
	auto const after_options =
		LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto const after_options_center =
		Point{after_options.nodes[anchor].x +
				  after_options.nodes[anchor].width / 2,
			  after_options.nodes[anchor].y +
				  after_options.nodes[anchor].height / 2};
	CHECK((view->get_origin() ==
		   Point{after_options_center.x - viewport.width / 2,
				 after_options_center.y - viewport.height / 2}));

	// An option that does not move the anchor box leaves the origin unchanged.
	auto const unchanged_origin = view->get_origin();
	auto color_options = view->get_options();
	color_options.edge_color = EdgeColorMode::NONE;
	view->set_options(color_options);
	view->validate();
	CHECK((view->get_origin() == unchanged_origin));
}

void test_WindowedGraphViewLayout() {
	std::fprintf(stderr,
			 "test_WindowedGraphViewLayout: rebuild inside validation\n");
	auto options = LayoutOptions{};
	options.max_node_label_width = 10;
	options.max_edge_label_width = 4;
	auto view = make_component<WindowedGraphView>();
	view->set_graph(make_chain_graph(), options);
	view->set_bounds(0, 0, 40, 12);
	view->validate();
	auto const before = view->get_viewport_size();

	CHECK(view->center_on_node(9));
	view->set_graph_highlight(GraphHighlight{{9}, {}});
	view->set_bounds(0, 0, 24, 8);
	view->validate();
	auto const viewport = view->get_viewport_size();
	CHECK((viewport != before));
	CHECK((view->get_view()->get_scene()->size == viewport));
	CHECK(view->is_valid());
	CHECK(view->get_view()->is_valid());
	auto const scene_node = view->scene_node_index(9);
	CHECK(scene_node.has_value());
	CHECK(view->get_view()->is_node_highlighted(*scene_node));
}
