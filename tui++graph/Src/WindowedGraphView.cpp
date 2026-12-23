#include <tui++/graph/WindowedGraphView.h>

#include <tui++/Screen.h>
#include <tui++/ScrollBar.h>
#include <tui++/TextMetrics.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/graph/GraphView.h>
#include <tui++/graph/LayeredLayout.h>
#include <tui++/graph/WindowedGraphViewUI.h>
#include <tui++/graph/WindowedLayout.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace tui::graph {

namespace {

void normalize_indices(std::vector<std::size_t> &indices) {
	std::sort(indices.begin(), indices.end());
	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
}

bool contains_index(std::vector<std::size_t> const &indices,
					std::size_t index) {
	return std::binary_search(indices.begin(), indices.end(), index);
}

} // namespace

WindowedGraphView::WindowedGraphView() = default;

void WindowedGraphView::set_graph(Graph graph) {
	this->set_graph(std::move(graph), this->options);
}

void WindowedGraphView::set_graph(Graph graph, LayoutOptions options) {
	auto const anchor = this->find_center_anchor();
	this->graph = std::move(graph);
	this->options = std::move(options);
	this->apply_placement(anchor, true);
}

void WindowedGraphView::set_options(LayoutOptions options) {
	auto const anchor = this->find_center_anchor();
	this->options = std::move(options);
	this->apply_placement(anchor, false);
}

std::optional<WindowedGraphView::CenterAnchor>
WindowedGraphView::find_center_anchor() const {
	if (this->viewport_width <= 0 or this->viewport_height <= 0) {
		return std::nullopt;
	}
	auto const viewport =
		Rectangle{ this->origin.x, this->origin.y, this->viewport_width,
				   this->viewport_height };
	auto const center = Point{ this->origin.x + this->viewport_width / 2,
							  this->origin.y + this->viewport_height / 2 };
	auto const &nodes = this->graph.get_nodes();
	auto const count = std::min(this->placement.nodes.size(), nodes.size());
	auto best_distance = std::numeric_limits<long long>::max();
	std::optional<CenterAnchor> anchor;
	for (auto i = std::size_t{ 0 }; i < count; ++i) {
		auto const &box = this->placement.nodes[i];
		if (not box.intersects(viewport)) {
			continue;
		}
		auto const box_center =
			Point{ box.x + box.width / 2, box.y + box.height / 2 };
		auto const dx = static_cast<long long>(box_center.x) - center.x;
		auto const dy = static_cast<long long>(box_center.y) - center.y;
		auto const distance = dx * dx + dy * dy;
		if (distance < best_distance) {
			best_distance = distance;
			anchor = CenterAnchor{ i, box_center, nodes[i].id };
		}
	}
	return anchor;
}

void WindowedGraphView::apply_placement(
	std::optional<CenterAnchor> const &anchor, bool match_by_id) {
	this->placement = LayeredLayout{}.place(this->graph, this->options);
	if (anchor) {
		std::optional<std::size_t> node;
		if (match_by_id) {
			auto const index = this->graph.find_node(anchor->id);
			if (index != Graph::npos) {
				node = index;
			}
		} else {
			node = anchor->node;
		}
		if (node and *node < this->placement.nodes.size()) {
			auto const &box = this->placement.nodes[*node];
			auto const box_center =
				Point{ box.x + box.width / 2, box.y + box.height / 2 };
			this->origin.x += box_center.x - anchor->center.x;
			this->origin.y += box_center.y - anchor->center.y;
		}
	}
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

std::vector<WindowedGraphView::SelectionTarget>
WindowedGraphView::get_selected_targets() const {
	std::vector<SelectionTarget> targets;
	if (not this->view) {
		return targets;
	}
	for (auto const &label : this->view->get_selected_labels()) {
		if (label.kind == GraphView::LabelKind::NODE) {
			if (auto graph_node = this->graph_node_at(label.index)) {
				targets.push_back(
					SelectionTarget{ GraphView::LabelKind::NODE, *graph_node });
			}
		} else if (label.kind == GraphView::LabelKind::EDGE) {
			if (auto graph_edge = this->graph_edge_at(label.index)) {
				targets.push_back(
					SelectionTarget{ GraphView::LabelKind::EDGE, *graph_edge });
			}
		}
	}
	return targets;
}

bool WindowedGraphView::has_view_focus() const {
	return this->view and this->view->is_focus_owner();
}

void WindowedGraphView::on_view_selection_changed() {
	if (this->syncing_child_state) {
		return;
	}
	this->pending_edge.reset();
	this->fire_event<ChangeEvent>(shared_from_this());
}

std::string WindowedGraphView::to_string() const {
	return describe("windowed graph view");
}

std::shared_ptr<laf::WindowedGraphViewUI> WindowedGraphView::get_ui() const {
	return std::static_pointer_cast<laf::WindowedGraphViewUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> WindowedGraphView::create_ui() {
	return std::make_shared<laf::WindowedGraphViewUI>();
}

void WindowedGraphView::init() {
	base::init();
	set_focusable(false);
	this->view = make_component<GraphView>();
	this->view->set_keyboard_navigation(false);
	this->view->add_listener(
		[weak = std::weak_ptr<WindowedGraphView>(
			 std::static_pointer_cast<WindowedGraphView>(shared_from_this()))](
			ChangeEvent &) {
			if (auto self = weak.lock()) {
				self->on_view_selection_changed();
			}
		});
	this->vertical_bar = make_component<ScrollBar>(Orientation::VERTICAL);
	this->horizontal_bar = make_component<ScrollBar>(Orientation::HORIZONTAL);
	this->vertical_bar->set_visible(false);
	this->horizontal_bar->set_visible(false);
	this->vertical_bar->set_focusable(false);
	this->horizontal_bar->set_focusable(false);
	// The bar models carry grid cells, not screen units: one arrow step is one
	// graph cell on both backends.
	this->vertical_bar->set_unit_increment(1);
	this->horizontal_bar->set_unit_increment(1);
	this->add(this->view);
	this->add(this->horizontal_bar);
	this->add(this->vertical_bar);

	this->vertical_bar->get_model()->add_listener(
		[this](ChangeEvent &) { this->on_scrollbar_changed(); });
	this->horizontal_bar->get_model()->add_listener(
		[this](ChangeEvent &) { this->on_scrollbar_changed(); });
}

void WindowedGraphView::add_notify() {
	if (auto ui = get_ui()) {
		ui->attach_to_window();
	}
	base::add_notify();
}

void WindowedGraphView::remove_notify() {
	if (auto ui = get_ui()) {
		ui->detach_from_window();
	}
	base::remove_notify();
}


void WindowedGraphView::set_pending_graph_edge(std::optional<std::size_t> edge) {
	if (edge and *edge >= this->graph.get_edges().size()) {
		edge.reset();
	}
	if (this->pending_edge == edge) {
		return;
	}
	this->pending_edge = edge;
	this->sync_pending_edge_to_view();
	this->fire_event<ChangeEvent>(shared_from_this());
}

void WindowedGraphView::sync_pending_edge_to_view() {
	if (not this->view) {
		return;
	}
	auto target = GraphView::LabelTarget{};
	if (this->pending_edge) {
		if (auto scene_edge = this->scene_edge_index(*this->pending_edge)) {
			target = GraphView::LabelTarget{GraphView::LabelKind::EDGE, *scene_edge};
		}
	}
	if (this->view->get_pending_edge() == target) {
		return;
	}
	this->syncing_child_state = true;
	this->view->set_pending_edge(target);
	this->syncing_child_state = false;
}


Point WindowedGraphView::reveal_origin_for_box(Rectangle const &box) const {
	auto result = this->origin;
	if (this->viewport_width <= 0 or this->viewport_height <= 0) {
		return result;
	}
	auto const mx = box.width + 2 <= this->viewport_width ? 1 : 0;
	auto const my = box.height + 2 <= this->viewport_height ? 1 : 0;
	if (box.x - mx < result.x) {
		result.x = box.x - mx;
	} else if (box.right() + mx > result.x + this->viewport_width) {
		result.x = box.right() + mx - this->viewport_width;
	}
	if (box.y - my < result.y) {
		result.y = box.y - my;
	} else if (box.bottom() + my > result.y + this->viewport_height) {
		result.y = box.bottom() + my - this->viewport_height;
	}
	result.x = std::clamp(
		result.x, 0,
		std::max(0, this->placement.size.width - this->viewport_width));
	result.y = std::clamp(
		result.y, 0,
		std::max(0, this->placement.size.height - this->viewport_height));
	return result;
}

bool WindowedGraphView::reveal_and_select_node(std::size_t graph_node,
											 bool extend) {
	if (graph_node >= this->placement.nodes.size() or
		graph_node >= this->graph.get_nodes().size()) {
		return false;
	}
	auto const new_origin =
		this->reveal_origin_for_box(this->placement.nodes[graph_node]);
	auto anchor_node = graph_node;
	if (extend and this->view) {
		auto const anchor = this->view->get_selection_anchor();
		if (anchor.kind == GraphView::LabelKind::NODE) {
			if (auto graph_anchor = this->graph_node_at(anchor.index)) {
				anchor_node = *graph_anchor;
			} else {
				anchor_node = graph_node;
			}
		} else {
			anchor_node = graph_node;
		}
	}
	if (not(new_origin == this->origin)) {
		this->origin = new_origin;
		this->clamp_origin();
		this->rebuild_window(
			true, std::pair<std::size_t, std::size_t>{anchor_node, graph_node});
		this->sync_scrollbars();
		return true;
	}
	if (not this->view) {
		return false;
	}
	auto const scene_node = this->scene_node_index(graph_node);
	if (not scene_node) {
		return false;
	}
	this->view->select(
		GraphView::LabelTarget{GraphView::LabelKind::NODE, *scene_node}, extend);
	return true;
}

Dimension WindowedGraphView::get_cell_size() const {
	auto const metrics = screen.get_text_metrics();
	if (not metrics) {
		return Dimension{ 1, 1 };
	}
	return Dimension{ std::max(1, metrics->get_char_width('M')),
					  std::max(1, metrics->get_line_height()) };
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
	auto const cell = get_cell_size();
	auto const columns = width / cell.width;
	auto const rows = height / cell.height;

	auto vertical = this->vertical_visible;
	auto horizontal = this->horizontal_visible;
	auto view_width_screen = 0;
	auto view_height_screen = 0;
	auto view_width = 1;
	auto view_height = 1;
	for (auto pass = 0; pass < 4; ++pass) {
		view_width_screen = width - (vertical ? cell.width : 0);
		view_height_screen = height - (horizontal ? cell.height : 0);
		view_width = std::max(1, view_width_screen / cell.width);
		view_height = std::max(1, view_height_screen / cell.height);
		auto const want_vertical = columns > 1 and
								   this->placement.size.height > view_height;
		auto const want_horizontal = rows > 1 and
									 this->placement.size.width > view_width;
		if (want_vertical == vertical and want_horizontal == horizontal) {
			break;
		}
		vertical = want_vertical;
		horizontal = want_horizontal;
	}
	view_width_screen = std::max(1, width - (vertical ? cell.width : 0));
	view_height_screen = std::max(1, height - (horizontal ? cell.height : 0));
	view_width = std::max(1, view_width_screen / cell.width);
	view_height = std::max(1, view_height_screen / cell.height);
	this->vertical_visible = vertical;
	this->horizontal_visible = horizontal;
	this->view->set_bounds(insets.left, insets.top, view_width_screen,
						   view_height_screen);
	this->vertical_bar->set_visible(vertical);
	this->horizontal_bar->set_visible(horizontal);
	if (vertical) {
		this->vertical_bar->set_bounds(insets.left + view_width_screen, insets.top,
									   cell.width, height);
	}
	if (horizontal) {
		this->horizontal_bar->set_bounds(insets.left, insets.top + view_height_screen,
										 view_width_screen, cell.height);
	}
	this->vertical_bar->set_block_increment(std::max(1, view_height - 1));
	this->horizontal_bar->set_block_increment(std::max(1, view_width - 1));
	if (view_width != this->viewport_width or
		view_height != this->viewport_height) {
		this->viewport_width = view_width;
		this->viewport_height = view_height;
		this->clamp_origin();
		this->rebuild_window(false);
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

void WindowedGraphView::rebuild_window(
	bool request_revalidate,
	std::optional<std::pair<std::size_t, std::size_t>> selection_nodes) {
	if (this->viewport_width <= 0 or this->viewport_height <= 0) {
		return;
	}
	auto windowed = WindowedLayout{}.layout(
		this->graph, this->placement, this->options,
		Rectangle{this->origin.x, this->origin.y, this->viewport_width,
				  this->viewport_height});
	this->window_node_to_graph = std::move(windowed.node_indices);
	this->window_edge_to_graph = std::move(windowed.edge_indices);
	auto anchor = GraphView::LabelTarget{};
	auto caret = GraphView::LabelTarget{};
	if (selection_nodes) {
		auto const find_scene = [this](std::size_t graph_node)
			-> std::optional<std::size_t> {
			for (auto i = std::size_t{0}; i < this->window_node_to_graph.size();
				 ++i) {
				if (this->window_node_to_graph[i] == graph_node) {
					return i;
				}
			}
			return std::nullopt;
		};
		if (auto caret_scene = find_scene(selection_nodes->second)) {
			caret = GraphView::LabelTarget{GraphView::LabelKind::NODE,
										   *caret_scene};
			if (auto anchor_scene = find_scene(selection_nodes->first)) {
				anchor = GraphView::LabelTarget{GraphView::LabelKind::NODE,
											*anchor_scene};
			} else {
				anchor = caret;
			}
		}
	}
	this->view->set_scene_with_selection(
		std::make_shared<GraphScene>(std::move(windowed.scene)),
		anchor, caret, request_revalidate);
	this->apply_highlight();
	this->sync_pending_edge_to_view();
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
