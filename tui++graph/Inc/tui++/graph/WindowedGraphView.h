#pragma once

#include <tui++/Component.h>
#include <tui++/Dimension.h>
#include <tui++/Point.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphNavigation.h>
#include <tui++/graph/GraphPlacement.h>
#include <tui++/graph/GraphView.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tui {

class KeyEvent;
class ScrollBar;

} // namespace tui

namespace tui::graph {

class WindowedGraphViewKeyForwarder;

// A scrollable window over a placed graph. The view owns a GraphView sized to
// the visible viewport and its vertical and horizontal scroll bars; scrolling
// rebuilds only the viewport-sized GraphScene through WindowedLayout.
//
//   - The scroll bars appear when the placement is larger than the viewport.
//   - Panning keeps the origin clamped to the placement.
//   - Graph indices in set_graph_highlight() are mapped to the current scene
//     indices on every rebuild, so a pan or center keeps the highlight.
//   - Selection changes in the owned GraphView are forwarded as ChangeEvent
//     notifications; get_selected_targets() maps them back to graph indices.
//   - Plain arrows select nodes across the whole placement, Ctrl+Right/
//     Ctrl+Down/Ctrl+Up/Ctrl+Left traverse outgoing edges, and Alt+Arrow and
//     Page keys pan the window. The pending edge is a graph edge index.
class WindowedGraphView : public ComponentExtension<Component, ChangeEvent> {
	using base = ComponentExtension<Component, ChangeEvent>;

public:
	// A selected graph node or edge; index refers to Graph's node/edge vector.
	struct SelectionTarget {
		GraphView::LabelKind kind = GraphView::LabelKind::NONE;
		std::size_t index = 0;

		bool operator==(SelectionTarget const &) const = default;
	};

	WindowedGraphView();

	// Replaces the graph, keeping the current layout options.
	void set_graph(Graph graph);
	// Replaces the graph and its layout options.
	void set_graph(Graph graph, LayoutOptions options);
	Graph const &get_graph() const { return this->graph; }

	LayoutOptions const &get_options() const { return this->options; }
	void set_options(LayoutOptions options);
	void set_flow(FlowDirection flow);
	FlowDirection get_flow() const { return this->options.flow; }

	// The owned child view is exposed for listeners, focus and selection
	// queries. The WindowedGraphView owns the scene and its index mappings;
	// callers must not call set_scene, set_highlight or selection mutators on
	// it directly.
	std::shared_ptr<GraphView> const &get_view() const { return this->view; }

	std::shared_ptr<ScrollBar> const &get_vertical_scroll_bar() const {
		return this->vertical_bar;
	}

	std::shared_ptr<ScrollBar> const &get_horizontal_scroll_bar() const {
		return this->horizontal_bar;
	}

	// Map, origin and viewport coordinates are grid cells, not screen units.
	Point get_origin() const { return this->origin; }

	Dimension get_map_size() const { return this->placement.size; }

	Dimension get_viewport_size() const {
		return Dimension{this->viewport_width, this->viewport_height};
	}

	void set_origin(int x, int y);
	void pan_by(int dx, int dy);

	bool center_on_node(std::size_t graph_node);
	bool center_on_edge(std::size_t graph_edge);

	// The selected labels mapped to graph node/edge indices, in visual order.
	std::vector<SelectionTarget> get_selected_targets() const;

	// The outgoing edge chosen by keyboard traversal, as a graph edge index.
	std::optional<std::size_t> get_pending_edge() const {
		return this->pending_edge;
	}

	// Whether the owned child GraphView currently has the keyboard focus.
	bool has_view_focus() const;

	// Highlight indices are graph node and edge indices, not scene indices.
	void set_graph_highlight(GraphHighlight highlight);
	void clear_graph_highlight();
	GraphHighlight const &get_graph_highlight() const {
		return this->graph_highlight;
	}

	// Current window mapping between scene and graph indices.
	std::optional<std::size_t> scene_node_index(std::size_t graph_node) const;
	std::optional<std::size_t> scene_edge_index(std::size_t graph_edge) const;
	std::optional<std::size_t> graph_node_at(std::size_t scene_node) const;
	std::optional<std::size_t> graph_edge_at(std::size_t scene_edge) const;

	std::string to_string() const override;

protected:
	void init() override;
	void do_layout() override;
	void add_notify() override;
	void remove_notify() override;

	// One graph grid cell in the screen's units (1x1 on text, the glyph cell
	// in pixels on sixel). The viewport state stays in grid cells; this is the
	// conversion point for child bounds.
	virtual Dimension get_cell_size() const;

private:
	struct CenterAnchor {
		std::size_t node = 0;
		Point center { };
		std::string id;
	};

	void layout_children();
	void clamp_origin();
	std::optional<CenterAnchor> find_center_anchor() const;
	void apply_placement(std::optional<CenterAnchor> const &anchor, bool match_by_id);
	void rebuild_window(bool request_revalidate = true, std::optional<std::pair<std::size_t, std::size_t>> selection_nodes = std::nullopt);
	void sync_scrollbars();
	void apply_highlight();
	void on_scrollbar_changed();
	void on_view_selection_changed();
	void on_key_pressed(KeyEvent &e);
	std::optional<std::size_t> current_selected_node() const;
	std::optional<std::size_t> edge_target(std::size_t graph_edge, std::size_t graph_node) const;
	std::vector<std::size_t> outgoing_edges(std::size_t graph_node) const;
	bool enter_edge_choice();
	bool cycle_pending_edge(int delta);
	bool follow_pending_edge();
	void set_pending_graph_edge(std::optional<std::size_t> edge);
	void clear_pending_edge();
	void sync_pending_edge_to_view();
	void collect_selectable_nodes(std::vector<Rectangle> &boxes, std::vector<std::size_t> &nodes) const;
	bool move_selection(GraphDirection direction, bool extend);
	bool select_boundary_node(bool last);
	bool reveal_and_select_node(std::size_t graph_node, bool extend);
	Point reveal_origin_for_box(Rectangle const &box) const;

	Graph graph{true};
	LayoutOptions options;
	GraphPlacement placement;
	std::shared_ptr<GraphView> view;
	std::shared_ptr<ScrollBar> vertical_bar;
	std::shared_ptr<ScrollBar> horizontal_bar;
	std::vector<std::size_t> window_node_to_graph;
	std::vector<std::size_t> window_edge_to_graph;
	Point origin{0, 0};
	int viewport_width = 0;
	int viewport_height = 0;
	bool vertical_visible = false;
	bool horizontal_visible = false;
	bool syncing_scrollbars = false;
	bool syncing_child_state = false;
	GraphHighlight graph_highlight;
	std::optional<std::size_t> pending_edge;
	std::shared_ptr<WindowedGraphViewKeyForwarder> key_forwarder;

	friend class WindowedGraphViewKeyForwarder;

	template <typename T, typename... Args>
		requires(is_component_v<T>)
	friend auto ::tui::make_component(Args &&...);
};

} // namespace tui::graph
