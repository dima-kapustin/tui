#pragma once

#include <tui++/Component.h>
#include <tui++/Dimension.h>
#include <tui++/Point.h>
#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphPlacement.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tui {

class GraphView;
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
class WindowedGraphView : public Component {
	using base = Component;

public:
	WindowedGraphView();

	void set_graph(Graph graph, LayoutOptions options = {});
	Graph const &get_graph() const { return this->graph; }

	LayoutOptions const &get_options() const { return this->options; }
	void set_options(LayoutOptions options);
	void set_flow(FlowDirection flow);
	FlowDirection get_flow() const { return this->options.flow; }

	std::shared_ptr<GraphView> const &get_view() const { return this->view; }

	std::shared_ptr<ScrollBar> const &get_vertical_scroll_bar() const {
		return this->vertical_bar;
	}

	std::shared_ptr<ScrollBar> const &get_horizontal_scroll_bar() const {
		return this->horizontal_bar;
	}

	Point get_origin() const { return this->origin; }

	Dimension get_map_size() const { return this->placement.size; }

	Dimension get_viewport_size() const {
		return Dimension{this->viewport_width, this->viewport_height};
	}

	void set_origin(int x, int y);
	void pan_by(int dx, int dy);

	bool center_on_node(std::size_t graph_node);
	bool center_on_edge(std::size_t graph_edge);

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

private:
	void layout_children();
	void clamp_origin();
	void rebuild_window();
	void sync_scrollbars();
	void apply_highlight();
	void on_scrollbar_changed();
	void on_key_pressed(KeyEvent &e);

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
	GraphHighlight graph_highlight;
	std::shared_ptr<WindowedGraphViewKeyForwarder> key_forwarder;

	friend class WindowedGraphViewKeyForwarder;

	template <typename T, typename... Args>
		requires(is_component_v<T>)
	friend auto ::tui::make_component(Args &&...);
};

} // namespace tui::graph
