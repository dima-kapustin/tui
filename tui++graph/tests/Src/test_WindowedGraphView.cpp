#include <tui++/BoundedRangeModel.h>
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/ScrollBar.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/InputEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/graph/GraphBuilder.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphView.h>
#include <tui++/graph/LayeredLayout.h>
#include <tui++/graph/WindowedGraphView.h>
#include <tui++/lookandfeel/LiveSwitch.h>

#include <algorithm>
#include <chrono>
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

Graph make_reordered_layered_graph() {
	auto const source = make_layered_graph();
	Graph graph{true};
	for (auto i = source.get_nodes().size(); i-- > 0;) {
		graph.add_node(source.get_nodes()[i].id, source.get_nodes()[i].label);
	}
	auto mapping = std::vector<std::size_t>(source.get_nodes().size());
	for (auto i = std::size_t{0}; i < source.get_nodes().size(); ++i) {
		mapping[i] = graph.find_node(source.get_nodes()[i].id);
	}
	for (auto const &edge : source.get_edges()) {
		graph.add_edge(mapping[edge.from], mapping[edge.to], edge.label);
	}
	return graph;
}

Point box_center(Rectangle const &box) {
	return {box.x + box.width / 2, box.y + box.height / 2};
}

Point clamp_origin(Point origin, Dimension map, Dimension viewport) {
	origin.x = std::clamp(origin.x, 0, std::max(0, map.width - viewport.width));
	origin.y =
		std::clamp(origin.y, 0, std::max(0, map.height - viewport.height));
	return origin;
}

void drain() {
	while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
	}
}

void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code,
				  InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
	drain();
	screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, modifiers);
	frame->dispatch_event(*screen.get_event_queue().pop());
	drain();
}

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
	CHECK(view->get_view()->is_valid());
	auto const scene_node = view->scene_node_index(9);
	CHECK(scene_node.has_value());
	CHECK(view->get_view()->is_node_highlighted(*scene_node));
}

Graph make_windowed_traversal_graph() {
	auto graph = Graph{true};
	auto start = graph.add_node("start", "start");
	auto left = graph.add_node("left", "left");
	auto right = graph.add_node("right", "right");
	auto far_node = graph.add_node("far", "far");
	auto end = graph.add_node("end", "end");
	graph.add_edge(start, left);
	graph.add_edge(start, right);
	graph.add_edge(right, far_node);
	graph.add_edge(far_node, end);
	return graph;
}

void test_WindowedGraphViewKeyboardTraversal() {
	std::fprintf(stderr,
				 "test_WindowedGraphViewKeyboardTraversal: edge traversal and "
				 "offscreen targets\n");
	auto view = make_component<WindowedGraphView>();
	view->set_graph(make_windowed_traversal_graph());

	auto frame = make_component<Frame>();
	frame->set_size({40, 12});
	auto content = frame->get_content_pane();
	content->set_layout(std::make_shared<BorderLayout>());
	content->add(view, BorderLayout::CENTER);
	frame->set_visible(true);
	drain();
	view->validate();
	view->get_view()->request_focus(FocusEvent::Cause::ACTIVATION);
	drain();
	CHECK(view->has_view_focus());

	// A live UI reinstall keeps the wheel listener and the key forwarder.
	laf::update_ui_tree(*view);
	drain();
	view->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 0, 0, 1);
	drain();
	CHECK(view->get_origin().y == 3);
	view->pan_by(0, -3);
	drain();

	auto const placement =
		LayeredLayout{}.place(view->get_graph(), view->get_options());
	CHECK(placement.nodes.size() == 5);
	auto const viewport = view->get_viewport_size();
	CHECK(viewport.height > 0);
	CHECK(placement.nodes[0].y < viewport.height);
	CHECK(placement.nodes[2].y < viewport.height);
	CHECK(placement.nodes[3].y >= viewport.height);

	auto changes = 0;
	view->add_listener([&changes](ChangeEvent &) { ++changes; });

	// Plain arrow selects the first node (start) when nothing is selected.
	dispatch_key(frame, KeyEvent::VK_DOWN);
	auto targets = view->get_selected_targets();
	CHECK(targets.size() == 1);
	CHECK((targets[0] == WindowedGraphView::SelectionTarget{
						GraphView::LabelKind::NODE, 0}));

	// Ctrl+Right chooses the first outgoing edge; Ctrl+Left cancels.
	auto const before_enter = changes;
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{0});
	CHECK(changes == before_enter + 1);
	auto const scene_edge0 = view->scene_edge_index(0);
	CHECK(scene_edge0.has_value());
	CHECK((view->get_view()->get_pending_edge() ==
		   GraphView::LabelTarget{GraphView::LabelKind::EDGE, *scene_edge0}));
	auto const before_cancel = changes;
	dispatch_key(frame, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN);
	CHECK(not view->get_pending_edge().has_value());
	CHECK(view->get_view()->get_pending_edge().kind ==
		  GraphView::LabelKind::NONE);
	CHECK(changes == before_cancel + 1);
	targets = view->get_selected_targets();
	CHECK(targets.size() == 1);
	CHECK((targets[0] == WindowedGraphView::SelectionTarget{
						GraphView::LabelKind::NODE, 0}));

	// Cycle to the second outgoing edge (start -> right) and follow it.
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{1});
	dispatch_key(frame, KeyEvent::VK_UP, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{0});
	dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{1});
	auto const before_follow = changes;
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(not view->get_pending_edge().has_value());
	targets = view->get_selected_targets();
	CHECK(targets.size() == 1);
	CHECK((targets[0] == WindowedGraphView::SelectionTarget{
						GraphView::LabelKind::NODE, 2}));
	CHECK(changes == before_follow + 1);
	CHECK(view->scene_node_index(2).has_value());

	// Choosing right -> far and following reveals the offscreen target and
	// selects it with one ChangeEvent.
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{2});
	auto const origin_before = view->get_origin();
	auto const before_reveal = changes;
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(not view->get_pending_edge().has_value());
	targets = view->get_selected_targets();
	CHECK(targets.size() == 1);
	CHECK((targets[0] == WindowedGraphView::SelectionTarget{
						GraphView::LabelKind::NODE, 3}));
	CHECK(changes == before_reveal + 1);
	auto const far_scene = view->scene_node_index(3);
	CHECK(far_scene.has_value());
	CHECK((view->get_view()->get_selection_caret() ==
		   GraphView::LabelTarget{GraphView::LabelKind::NODE, *far_scene}));
	auto const origin_after = view->get_origin();
	CHECK(not(origin_after == origin_before));
	auto const scene = view->get_view()->get_scene();
	CHECK(scene != nullptr);
	auto const &far_bounds = scene->nodes[*far_scene].bounds;
	CHECK(far_bounds.x >= 0);
	CHECK(far_bounds.y >= 0);
	CHECK(far_bounds.right() <= scene->size.width);
	CHECK(far_bounds.bottom() <= scene->size.height);

	// Alt+Arrow pans and clears selection and pending edge.
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{3});
	auto const origin_before_pan = view->get_origin();
	dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::ALT_DOWN);
	CHECK(view->get_origin().y == origin_before_pan.y + 4);
	CHECK(not view->get_pending_edge().has_value());
	CHECK(view->get_selected_targets().empty());
	auto const origin_after_alt = view->get_origin();
	dispatch_key(frame, KeyEvent::VK_PAGE_DOWN);
	CHECK(view->get_origin().y > origin_after_alt.y);

	// Undirected edges are traversable in either direction.
	auto undirected = Graph{false};
	undirected.add_node("a", "a");
	undirected.add_node("b", "b");
	undirected.add_edge(0, 1);
	view->set_graph(std::move(undirected));
	view->validate();
	view->get_view()->request_focus(FocusEvent::Cause::ACTIVATION);
	drain();
	view->get_view()->clear_selection();
	drain();
	dispatch_key(frame, KeyEvent::VK_RIGHT);
	targets = view->get_selected_targets();
	CHECK(targets.size() == 1);
	CHECK((targets[0] == WindowedGraphView::SelectionTarget{
						GraphView::LabelKind::NODE, 0}));
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{0});
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(not view->get_pending_edge().has_value());
	targets = view->get_selected_targets();
	CHECK(targets.size() == 1);
	CHECK((targets[0] == WindowedGraphView::SelectionTarget{
						GraphView::LabelKind::NODE, 1}));
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	CHECK(view->get_pending_edge() == std::optional<std::size_t>{0});
	dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
	targets = view->get_selected_targets();
	CHECK(targets.size() == 1);
	CHECK((targets[0] == WindowedGraphView::SelectionTarget{
						GraphView::LabelKind::NODE, 0}));

	frame->set_visible(false);
	drain();
}

void test_WindowedGraphViewSelection() {
	std::fprintf(stderr,
				 "test_WindowedGraphViewSelection: selection targets and events\n");
	auto options = LayoutOptions{};
	options.max_node_label_width = 10;
	options.max_edge_label_width = 4;
	auto view = make_component<WindowedGraphView>();
	view->set_graph(make_chain_graph(), options);
	view->set_bounds(0, 0, 40, 12);
	view->validate();

	auto changes = 0;
	view->add_listener([&changes](ChangeEvent &) { ++changes; });
	CHECK(view->get_selected_targets().empty());

	view->get_view()->select_all();
	CHECK(changes == 1);
	auto const selected = view->get_view()->get_selected_labels();
	CHECK(not selected.empty());
	auto const targets = view->get_selected_targets();
	CHECK(targets.size() == selected.size());
	for (auto i = std::size_t{0}; i < selected.size(); ++i) {
		CHECK(targets[i].kind == selected[i].kind);
		if (selected[i].kind == GraphView::LabelKind::NODE) {
			auto const node = view->graph_node_at(selected[i].index);
			CHECK(node.has_value());
			CHECK(targets[i].index == *node);
			CHECK(targets[i].index < view->get_graph().get_nodes().size());
		} else if (selected[i].kind == GraphView::LabelKind::EDGE) {
			auto const edge = view->graph_edge_at(selected[i].index);
			CHECK(edge.has_value());
			CHECK(targets[i].index == *edge);
			CHECK(targets[i].index < view->get_graph().get_edges().size());
		}
	}

	// Selecting the same range again does not fire.
	view->get_view()->select_all();
	CHECK(changes == 1);

	view->get_view()->clear_selection();
	CHECK(changes == 2);
	CHECK(view->get_selected_targets().empty());

	// Rebuilding the window replaces the scene and clears the selection.
	view->get_view()->select_all();
	CHECK(changes == 3);
	view->pan_by(0, 4);
	CHECK(changes == 4);
	CHECK(view->get_selected_targets().empty());
}

void test_WindowedGraphViewFocus() {
	std::fprintf(stderr,
				 "test_WindowedGraphViewFocus: owned view focus query\n");
	auto view = make_component<WindowedGraphView>();
	view->set_graph(make_chain_graph());
	CHECK(not view->has_view_focus());

	auto frame = make_component<Frame>();
	frame->set_size(screen.get_size());
	auto content = frame->get_content_pane();
	content->set_layout(std::make_shared<BorderLayout>());
	content->add(view, BorderLayout::CENTER);
	auto other = make_component<GraphView>();
	auto other_scene = std::make_shared<GraphScene>();
	other_scene->size = {10, 3};
	other->set_scene(other_scene);
	content->add(other, BorderLayout::SOUTH);
	frame->set_visible(true);
	drain();
	CHECK(not view->get_view()->is_focus_owner());
	CHECK(not view->has_view_focus());

	view->get_view()->request_focus(FocusEvent::Cause::ACTIVATION);
	drain();
	CHECK(view->get_view()->is_focus_owner());
	CHECK(view->has_view_focus());

	other->request_focus(FocusEvent::Cause::ACTIVATION);
	drain();
	CHECK(other->is_focus_owner());
	CHECK(not view->get_view()->is_focus_owner());
	CHECK(not view->has_view_focus());

	frame->set_visible(false);
	drain();
}

void test_WindowedGraphViewSetGraph() {
	std::fprintf(stderr,
				 "test_WindowedGraphViewSetGraph: options and center anchors\n");
	auto options = LayoutOptions{};
	options.max_node_label_width = 10;
	options.max_edge_label_width = 4;

	auto view = make_component<WindowedGraphView>();
	view->set_graph(make_layered_graph(), options);
	view->set_bounds(0, 0, 40, 12);
	view->validate();
	auto const viewport = view->get_viewport_size();

	auto const anchor = std::size_t{17};
	CHECK(view->center_on_node(anchor));
	auto const before = LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto const before_origin = view->get_origin();
	auto const before_center = box_center(before.nodes[anchor]);

	// One-argument set_graph keeps the options and re-anchors by node id even
	// when the replacement changes node order and placement.
	auto reordered = make_reordered_layered_graph();
	view->set_graph(std::move(reordered));
	CHECK(view->get_options().max_node_label_width == 10);
	CHECK(view->get_options().max_edge_label_width == 4);
	CHECK((view->get_options().flow == FlowDirection::DOWN));
	view->validate();
	CHECK((view->get_viewport_size() == viewport));
	auto const reordered_index = view->get_graph().find_node("n-17");
	CHECK(reordered_index != Graph::npos);
	auto const after =
		LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto expected = before_origin;
	auto const after_center = box_center(after.nodes[reordered_index]);
	expected.x += after_center.x - before_center.x;
	expected.y += after_center.y - before_center.y;
	expected = clamp_origin(expected, after.size, viewport);
	CHECK((view->get_origin() == expected));

	// Two-argument set_graph replaces options and preserves the anchor point.
	CHECK(view->center_on_node(reordered_index));
	auto const before_options =
		LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto const before_options_origin = view->get_origin();
	auto const before_options_center =
		box_center(before_options.nodes[reordered_index]);
	auto next_options = view->get_options();
	next_options.max_node_label_width = 3;
	next_options.max_edge_label_width = 2;
	next_options.layer_spacing += 2;
	view->set_graph(make_layered_graph(), next_options);
	CHECK(view->get_options().max_node_label_width == 3);
	CHECK(view->get_options().max_edge_label_width == 2);
	CHECK(view->get_options().layer_spacing == next_options.layer_spacing);
	view->validate();
	CHECK((view->get_viewport_size() == viewport));
	auto const next_index = view->get_graph().find_node("n-17");
	CHECK(next_index != Graph::npos);
	auto const after_options =
		LayeredLayout{}.place(view->get_graph(), view->get_options());
	auto expected_options = before_options_origin;
	auto const after_options_center =
		box_center(after_options.nodes[next_index]);
	expected_options.x += after_options_center.x - before_options_center.x;
	expected_options.y += after_options_center.y - before_options_center.y;
	expected_options =
		clamp_origin(expected_options, after_options.size, viewport);
	CHECK((view->get_origin() == expected_options));

	// A graph with no matching id falls back to a clamped origin.
	auto unrelated = Graph{true};
	for (auto i = 0; i < 6; ++i) {
		unrelated.add_node("other-" + std::to_string(i), "other");
	}
	view->set_graph(std::move(unrelated));
	view->validate();
	auto const origin = view->get_origin();
	CHECK(origin.x >= 0);
	CHECK(origin.y >= 0);
	CHECK(origin.x <= std::max(0, view->get_map_size().width -
									  view->get_viewport_size().width));
	CHECK(origin.y <= std::max(0, view->get_map_size().height -
									  view->get_viewport_size().height));

	// An empty graph clamps to the origin without crashing.
	view->set_graph(Graph{true});
	view->validate();
	CHECK((view->get_origin() == Point{0, 0}));
	CHECK(view->get_selected_targets().empty());
}

void test_IndexedGraphBuilder() {
	std::fprintf(stderr,
				 "test_IndexedGraphBuilder: sparse source indices and mappings\n");
	auto builder = IndexedGraphBuilder{};
	CHECK(builder.get_graph().is_directed());
	CHECK(builder.add_node(10, "a", "Alpha") == 0);
	CHECK(builder.add_node(42, "b", "Beta") == 1);
	CHECK((builder.graph_node_index(10) == std::size_t{0}));
	CHECK((builder.graph_node_index(42) == std::size_t{1}));
	CHECK(not builder.graph_node_index(7).has_value());
	CHECK((builder.source_node_index(0) == std::size_t{10}));
	CHECK((builder.source_node_index(1) == std::size_t{42}));
	CHECK(not builder.source_node_index(2).has_value());

	// Repeating a source leaves the existing mapping untouched.
	CHECK(builder.add_node(10, "ignored", "Ignored") == 0);
	CHECK(builder.get_graph().get_nodes()[0].label == "Alpha");
	// A duplicate id reuses the graph node but keeps the first inverse map.
	CHECK(builder.add_node(99, "a", "Again") == 0);
	CHECK((builder.graph_node_index(99) == std::size_t{0}));
	CHECK((builder.source_node_index(0) == std::size_t{10}));

	auto color = Color{10, 20, 30};
	CHECK(builder.add_edge(200, 10, 42, "first", 2.5, color) == 0);
	CHECK((builder.graph_edge_index(200) == std::size_t{0}));
	CHECK((builder.source_edge_index(0) == std::size_t{200}));
	auto const &edge = builder.get_graph().get_edges()[0];
	CHECK(edge.from == 0);
	CHECK(edge.to == 1);
	CHECK(edge.label == "first");
	CHECK(edge.weight == 2.5);
	CHECK(edge.color == color);

	// Repeating an edge source returns the existing edge; unmapped endpoints
	// are rejected without recording a mapping.
	CHECK(builder.add_edge(200, 42, 10, "ignored") == 0);
	CHECK(builder.get_graph().get_edges().size() == 1);
	CHECK(builder.add_edge(201, 10, 999) == Graph::npos);
	CHECK(not builder.graph_edge_index(201).has_value());
	CHECK(builder.get_graph().get_edges().size() == 1);
	CHECK(builder.add_edge(202, 999, 10) == Graph::npos);

	// Callers mutate attributes through get_graph().
	builder.get_graph().get_nodes()[1].label = "Changed";
	builder.get_graph().get_edges()[0].weight = 4.0;
	CHECK(builder.get_graph().get_nodes()[1].label == "Changed");
	CHECK(builder.get_graph().get_edges()[0].weight == 4.0);

	// take_graph moves the result out and leaves an empty builder with the
	// same directedness and no stale mappings.
	builder.add_node(7, "c", "Gamma");
	auto graph = builder.take_graph();
	CHECK(graph.get_nodes().size() == 3);
	CHECK(graph.get_edges().size() == 1);
	CHECK(builder.get_graph().get_nodes().empty());
	CHECK(builder.get_graph().get_edges().empty());
	CHECK(builder.get_graph().is_directed());
	CHECK(not builder.graph_node_index(10).has_value());
	CHECK(not builder.graph_edge_index(200).has_value());
	CHECK(not builder.source_node_index(0).has_value());
	CHECK(not builder.source_edge_index(0).has_value());
	CHECK(builder.add_node(10, "a", "Alpha") == 0);

	auto undirected = IndexedGraphBuilder{false};
	CHECK(not undirected.get_graph().is_directed());
	undirected.add_node(5, "u");
	auto undirected_graph = undirected.take_graph();
	CHECK(not undirected_graph.is_directed());
	CHECK(not undirected.get_graph().is_directed());

	// Integration: selection targets map from scene indices back to builder
	// graph indices and then to the caller's source indices.
	auto view_builder = IndexedGraphBuilder{};
	auto const a = view_builder.add_node(100, "na", "alpha");
	auto const b = view_builder.add_node(200, "nb", "beta");
	view_builder.add_edge(900, 100, 200, "ab");
	CHECK((view_builder.source_node_index(a) == std::size_t{100}));
	CHECK((view_builder.source_node_index(b) == std::size_t{200}));
	CHECK((view_builder.source_edge_index(0) == std::size_t{900}));
	auto view = make_component<WindowedGraphView>();
	view->set_graph(view_builder.take_graph(), LayoutOptions{});
	view->set_bounds(0, 0, 60, 20);
	view->validate();
	view->get_view()->select_all();
	auto const targets = view->get_selected_targets();
	CHECK(targets.size() == 3);
	auto seen_nodes = 0;
	auto seen_edges = 0;
	for (auto const &target : targets) {
		if (target.kind == GraphView::LabelKind::NODE) {
			CHECK(target.index == a or target.index == b);
			++seen_nodes;
		} else if (target.kind == GraphView::LabelKind::EDGE) {
			CHECK(target.index == 0);
			++seen_edges;
		}
	}
	CHECK(seen_nodes == 2);
	CHECK(seen_edges == 1);
}
