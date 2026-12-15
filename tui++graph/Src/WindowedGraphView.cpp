#include <tui++/graph/WindowedGraphView.h>

#include <tui++/Screen.h>
#include <tui++/ScrollBar.h>
#include <tui++/TextMetrics.h>
#include <tui++/Window.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/graph/GraphView.h>
#include <tui++/graph/LayeredLayout.h>
#include <tui++/graph/WindowedLayout.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace tui::graph {

namespace {

constexpr int PAN_STEP = 4;

void normalize_indices(std::vector<std::size_t> &indices) {
	std::sort(indices.begin(), indices.end());
	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
}

bool contains_index(std::vector<std::size_t> const &indices,
					std::size_t index) {
	return std::binary_search(indices.begin(), indices.end(), index);
}

} // namespace

class WindowedGraphViewKeyForwarder final : public EventListener<KeyEvent> {
	std::weak_ptr<WindowedGraphView> view;

public:
	explicit WindowedGraphViewKeyForwarder(
		std::weak_ptr<WindowedGraphView> const &view) :
		view(view) {}

	void key_pressed(KeyEvent &e) override {
		if (auto view = this->view.lock()) {
			view->on_key_pressed(e);
		}
	}

	void key_typed(KeyEvent &) override {}
};

WindowedGraphView::WindowedGraphView() = default;

void WindowedGraphView::set_graph(Graph graph, LayoutOptions options) {
	this->graph = std::move(graph);
	this->options = std::move(options);
	this->placement = LayeredLayout{}.place(this->graph, this->options);
	this->clamp_origin();
	this->rebuild_window();
	this->sync_scrollbars();
	this->revalidate();
}

void WindowedGraphView::set_options(LayoutOptions options) {
	this->options = std::move(options);
	this->placement = LayeredLayout{}.place(this->graph, this->options);
	this->clamp_origin();
	this->rebuild_window();
	this->sync_scrollbars();
	this->revalidate();
}

void WindowedGraphView::set_flow(FlowDirection flow) {
	auto next = this->options;
	next.flow = flow;
	this->set_options(std::move(next));
}

void WindowedGraphView::set_origin(int x, int y) {
	x = std::clamp(
		x, 0, std::max(0, this->placement.size.width - this->viewport_width));
	y = std::clamp(
		y, 0, std::max(0, this->placement.size.height - this->viewport_height));
	if (x == this->origin.x and y == this->origin.y) {
		this->sync_scrollbars();
		return;
	}
	this->origin = {x, y};
	this->rebuild_window();
	this->sync_scrollbars();
}

void WindowedGraphView::pan_by(int dx, int dy) {
	this->set_origin(this->origin.x + dx, this->origin.y + dy);
}

bool WindowedGraphView::center_on_node(std::size_t graph_node) {
	if (graph_node >= this->placement.nodes.size()) {
		return false;
	}
	auto const &box = this->placement.nodes[graph_node];
	this->set_origin(box.x + box.width / 2 - this->viewport_width / 2,
					 box.y + box.height / 2 - this->viewport_height / 2);
	return true;
}

bool WindowedGraphView::center_on_edge(std::size_t graph_edge) {
	if (graph_edge >= this->graph.get_edges().size()) {
		return false;
	}
	auto const &edge = this->graph.get_edges()[graph_edge];
	if (edge.from >= this->placement.nodes.size() or
		edge.to >= this->placement.nodes.size()) {
		return false;
	}
	auto const &from = this->placement.nodes[edge.from];
	auto const &to = this->placement.nodes[edge.to];
	this->set_origin((from.x + from.width / 2 + to.x + to.width / 2) / 2 -
						 this->viewport_width / 2,
					 (from.y + from.height / 2 + to.y + to.height / 2) / 2 -
						 this->viewport_height / 2);
	return true;
}

void WindowedGraphView::set_graph_highlight(GraphHighlight highlight) {
	normalize_indices(highlight.nodes);
	normalize_indices(highlight.edges);
	this->graph_highlight = std::move(highlight);
	this->apply_highlight();
}

void WindowedGraphView::clear_graph_highlight() {
	this->set_graph_highlight({});
}

std::optional<std::size_t>
WindowedGraphView::scene_node_index(std::size_t graph_node) const {
	for (auto i = std::size_t{0}; i < this->window_node_to_graph.size(); ++i) {
		if (this->window_node_to_graph[i] == graph_node) {
			return i;
		}
	}
	return std::nullopt;
}

std::optional<std::size_t>
WindowedGraphView::scene_edge_index(std::size_t graph_edge) const {
	for (auto i = std::size_t{0}; i < this->window_edge_to_graph.size(); ++i) {
		if (this->window_edge_to_graph[i] == graph_edge) {
			return i;
		}
	}
	return std::nullopt;
}

std::optional<std::size_t>
WindowedGraphView::graph_node_at(std::size_t scene_node) const {
	if (scene_node >= this->window_node_to_graph.size()) {
		return std::nullopt;
	}
	return this->window_node_to_graph[scene_node];
}

std::optional<std::size_t>
WindowedGraphView::graph_edge_at(std::size_t scene_edge) const {
	if (scene_edge >= this->window_edge_to_graph.size()) {
		return std::nullopt;
	}
	return this->window_edge_to_graph[scene_edge];
}

std::string WindowedGraphView::to_string() const {
	return describe("windowed graph view");
}

void WindowedGraphView::init() {
	base::init();
	set_focusable(false);
	this->view = make_component<GraphView>();
	this->vertical_bar = make_component<ScrollBar>(Orientation::VERTICAL);
	this->horizontal_bar = make_component<ScrollBar>(Orientation::HORIZONTAL);
	this->vertical_bar->set_visible(false);
	this->horizontal_bar->set_visible(false);
	this->vertical_bar->set_focusable(false);
	this->horizontal_bar->set_focusable(false);
	this->add(this->view);
	this->add(this->horizontal_bar);
	this->add(this->vertical_bar);

	this->vertical_bar->get_model()->add_listener(
		[this](ChangeEvent &) { this->on_scrollbar_changed(); });
	this->horizontal_bar->get_model()->add_listener(
		[this](ChangeEvent &) { this->on_scrollbar_changed(); });
	this->add_listener([this](MouseWheelEvent &e) {
		if (e.wheel_rotation == 0) {
			return;
		}
		auto const amount = (e.wheel_rotation < 0 ? -3 : 3);
		if ((e.modifiers & InputEvent::SHIFT_DOWN) != 0) {
			this->pan_by(amount, 0);
		} else {
			this->pan_by(0, amount);
		}
		e.consume();
	});
}

void WindowedGraphView::add_notify() {
	base::add_notify();
	if (auto window = get_containing_window()) {
		this->key_forwarder = std::make_shared<WindowedGraphViewKeyForwarder>(
			std::static_pointer_cast<WindowedGraphView>(shared_from_this()));
		window->add_listener(this->key_forwarder);
	}
}

void WindowedGraphView::remove_notify() {
	if (auto window = get_containing_window(); window and this->key_forwarder) {
		window->remove_listener(this->key_forwarder);
	}
	this->key_forwarder.reset();
	base::remove_notify();
}

void WindowedGraphView::on_key_pressed(KeyEvent &e) {
	if (e.id != KeyEvent::KEY_PRESSED or e.consumed) {
		return;
	}
	if (not this->view->is_focus_owner()) {
		return;
	}
	switch (e.get_key_code()) {
	case KeyEvent::VK_LEFT:
		this->pan_by(-PAN_STEP, 0);
		break;
	case KeyEvent::VK_RIGHT:
		this->pan_by(PAN_STEP, 0);
		break;
	case KeyEvent::VK_UP:
		this->pan_by(0, -PAN_STEP);
		break;
	case KeyEvent::VK_DOWN:
		this->pan_by(0, PAN_STEP);
		break;
	case KeyEvent::VK_PAGE_UP:
		this->pan_by(0, -std::max(1, this->viewport_height - 1));
		break;
	case KeyEvent::VK_PAGE_DOWN:
		this->pan_by(0, std::max(1, this->viewport_height - 1));
		break;
	default:
		return;
	}
	e.consume();
}

void WindowedGraphView::do_layout() {
	base::do_layout();
	this->layout_children();
}

void WindowedGraphView::layout_children() {
	auto const insets = get_insets();
	auto const width = get_width() - insets.left - insets.right;
	auto const height = get_height() - insets.top - insets.bottom;
	if (width <= 0 or height <= 0) {
		return;
	}
	auto const metrics = screen.get_text_metrics();
	auto const bar_width =
		metrics ? std::max(1, metrics->get_char_width('M')) : 1;
	auto const bar_height =
		metrics ? std::max(1, metrics->get_line_height()) : 1;

	auto vertical = this->vertical_visible;
	auto horizontal = this->horizontal_visible;
	for (auto pass = 0; pass < 4; ++pass) {
		auto const view_width = width - (vertical ? bar_width : 0);
		auto const view_height = height - (horizontal ? bar_height : 0);
		auto const want_vertical = width > bar_width and view_width > 0 and
								   this->placement.size.height > view_height;
		auto const want_horizontal = height > bar_height and view_height > 0 and
									 this->placement.size.width > view_width;
		if (want_vertical == vertical and want_horizontal == horizontal) {
			break;
		}
		vertical = want_vertical;
		horizontal = want_horizontal;
	}
	auto const view_width = std::max(1, width - (vertical ? bar_width : 0));
	auto const view_height =
		std::max(1, height - (horizontal ? bar_height : 0));
	this->vertical_visible = vertical;
	this->horizontal_visible = horizontal;
	this->view->set_bounds(insets.left, insets.top, view_width, view_height);
	this->vertical_bar->set_visible(vertical);
	this->horizontal_bar->set_visible(horizontal);
	if (vertical) {
		this->vertical_bar->set_bounds(insets.left + view_width, insets.top,
									   bar_width, height);
	}
	if (horizontal) {
		this->horizontal_bar->set_bounds(insets.left, insets.top + view_height,
										 view_width, bar_height);
	}
	this->vertical_bar->set_block_increment(
		std::max(1, view_height - this->vertical_bar->get_unit_increment()));
	this->horizontal_bar->set_block_increment(
		std::max(1, view_width - this->horizontal_bar->get_unit_increment()));
	if (view_width != this->viewport_width or
		view_height != this->viewport_height) {
		this->viewport_width = view_width;
		this->viewport_height = view_height;
		this->clamp_origin();
		this->rebuild_window();
	}
	this->sync_scrollbars();
}

void WindowedGraphView::clamp_origin() {
	this->origin.x = std::clamp(
		this->origin.x, 0,
		std::max(0, this->placement.size.width - this->viewport_width));
	this->origin.y = std::clamp(
		this->origin.y, 0,
		std::max(0, this->placement.size.height - this->viewport_height));
}

void WindowedGraphView::rebuild_window() {
	if (this->viewport_width <= 0 or this->viewport_height <= 0) {
		return;
	}
	auto windowed = WindowedLayout{}.layout(
		this->graph, this->placement, this->options,
		Rectangle{this->origin.x, this->origin.y, this->viewport_width,
				  this->viewport_height});
	this->window_node_to_graph = std::move(windowed.node_indices);
	this->window_edge_to_graph = std::move(windowed.edge_indices);
	this->view->set_scene(
		std::make_shared<GraphScene>(std::move(windowed.scene)));
	this->apply_highlight();
}

void WindowedGraphView::sync_scrollbars() {
	if (not this->vertical_bar or not this->horizontal_bar) {
		return;
	}
	this->syncing_scrollbars = true;
	this->horizontal_bar->get_model()->set_range_properties(
		this->origin.x, this->viewport_width, 0,
		std::max(0, this->placement.size.width));
	this->vertical_bar->get_model()->set_range_properties(
		this->origin.y, this->viewport_height, 0,
		std::max(0, this->placement.size.height));
	this->syncing_scrollbars = false;
}

void WindowedGraphView::apply_highlight() {
	if (not this->view) {
		return;
	}
	auto scene_highlight = GraphHighlight{};
	for (auto i = std::size_t{0}; i < this->window_node_to_graph.size(); ++i) {
		if (contains_index(this->graph_highlight.nodes,
						   this->window_node_to_graph[i])) {
			scene_highlight.nodes.push_back(i);
		}
	}
	for (auto i = std::size_t{0}; i < this->window_edge_to_graph.size(); ++i) {
		if (contains_index(this->graph_highlight.edges,
						   this->window_edge_to_graph[i])) {
			scene_highlight.edges.push_back(i);
		}
	}
	this->view->set_highlight(std::move(scene_highlight));
}

void WindowedGraphView::on_scrollbar_changed() {
	if (this->syncing_scrollbars) {
		return;
	}
	auto const x = this->horizontal_bar->get_value();
	auto const y = this->vertical_bar->get_value();
	this->set_origin(x, y);
}

} // namespace tui::graph
