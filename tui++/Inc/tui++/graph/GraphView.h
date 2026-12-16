#pragma once

#include <tui++/Component.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphNavigation.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace tui {

struct GraphScene;
class GraphPopupMenu;
class GraphViewDragObserver;
class GraphViewKeyForwarder;
class KeyEvent;
class MousePressEvent;
class Viewport;

namespace laf {
class GraphViewUI;
}

// Displays a GraphScene on the text or sixel backend. The scene is in grid
// units; the look-and-feel delegate maps them to cells or pixels.
//
//   - Hovering a shortened node or edge label expands it in place as an
//     overlay; the scene itself never changes. The hover target lives here so
//     the text and sixel delegates paint the same state.
//   - A label can be selected by clicking it, by dragging across labels, or
//     from the context menu (Copy, Copy Label, Select Label, Select All).
//     Copy writes the full source labels, including text hidden by a width cap.
//     Arrow keys select a node spatially and Ctrl+Right/Ctrl+Down/Ctrl+Up
//     traverse outgoing edges: choosing an edge highlights it, and following it
//     selects its target node. A ChangeEvent fires after the selection or the
//     pending edge changes or is cleared by a new scene.
class GraphView: public ComponentExtension<Component, ChangeEvent> {
  using base = ComponentExtension<Component, ChangeEvent>;

public:
  enum class LabelKind { NONE, NODE, EDGE };

  struct LabelTarget {
    LabelKind kind = LabelKind::NONE;
    std::size_t index = 0;

    bool operator==(LabelTarget const &) const = default;
  };

  using HoverKind = LabelKind;
  using HoverTarget = LabelTarget;

  GraphView();

  // Replaces the scene and clears hover, selection, highlight and pending
  // edge. A container that sizes the view itself may pass false to repaint
  // without scheduling another validation pass.
  void set_scene(std::shared_ptr<GraphScene const> new_scene, bool revalidate = true);

  // The same swap, restoring a selection in the same update so listeners see
  // one ChangeEvent when the net selection or pending edge changed.
  void set_scene_with_selection(std::shared_ptr<GraphScene const> new_scene,
                                LabelTarget selection_anchor, LabelTarget selection_caret,
                                bool revalidate = true);

  std::shared_ptr<GraphScene const> const& get_scene() const {
    return this->scene;
  }

  LabelTarget get_hover_target() const {
    return this->hover;
  }

  void set_hover_target(LabelTarget target);

  // Highlighted scene nodes and edges. The indices are normalized to sorted,
  // unique order; set_scene clears the highlight alongside hover and selection.
  void set_highlight(GraphHighlight highlight);
  void clear_highlight();

  GraphHighlight const& get_highlight() const {
    return this->highlight;
  }

  bool is_node_highlighted(std::size_t index) const;
  bool is_edge_highlighted(std::size_t index) const;

  // An explicit style overrides the GraphView.Highlight theme defaults; an
  // empty optional returns to the theme.
  void set_highlight_style(std::optional<GraphHighlightStyle> style);

  std::optional<GraphHighlightStyle> const& get_highlight_style() const {
    return this->highlight_style;
  }

  LabelTarget hit_test(int x, int y) const;

  bool has_selection() const {
    return this->selection_anchor.kind != LabelKind::NONE and this->selection_caret.kind != LabelKind::NONE;
  }

  // The selected labels in visual reading order. Labels with an empty text
  // are not selectable.
  std::vector<LabelTarget> get_selected_labels() const;

  bool is_label_selected(LabelTarget target) const;

  // Selects a label; extend keeps the existing anchor when a selection exists.
  void select(LabelTarget target, bool extend = false);
  LabelTarget get_selection_anchor() const {
    return this->selection_anchor;
  }
  LabelTarget get_selection_caret() const {
    return this->selection_caret;
  }

  // The edge chosen while traversing outgoing edges; its route is painted in
  // the hover colours. Cleared by selection changes and set_scene.
  LabelTarget get_pending_edge() const {
    return this->pending_edge;
  }
  void set_pending_edge(LabelTarget target);

  // Keyboard node and edge traversal; WindowedGraphView disables this on its
  // child to own graph-wide traversal itself.
  void set_keyboard_navigation(bool enabled) {
    this->keyboard_navigation = enabled;
  }
  bool is_keyboard_navigation_enabled() const {
    return this->keyboard_navigation;
  }

  // Copies the selected labels, one per line, to the clipboard.
  void copy();

  void select_all();
  void clear_selection();

  // The label under the last press: the target of the context menu's Copy
  // Label and Select Label rows.
  LabelTarget get_context_label() const;
  bool has_context_label() const;
  void select_label();
  void copy_label();

  Point get_popup_menu_location() const override;

protected:
  std::shared_ptr<laf::GraphViewUI> get_ui() const;

  virtual void init() override;
  virtual void add_notify() override;
  virtual void remove_notify() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  Rectangle hover_damage(GraphScene const &scene, LabelTarget target) const;
  void repaint_grid(Rectangle const &rect);

  LabelTarget label_at(int gx, int gy) const;
  void set_selection(LabelTarget anchor, LabelTarget caret);
  std::optional<std::size_t> current_selected_node() const;
  std::vector<std::size_t> outgoing_edges(GraphScene const &scene, std::size_t node) const;
  bool navigate_node(GraphDirection direction, bool extend);
  bool select_boundary_node(bool last);
  bool enter_edge_choice();
  bool cycle_pending_edge(int delta);
  bool follow_pending_edge();
  std::shared_ptr<Viewport> get_viewport() const;
  void reveal_selection();
  void on_mouse_pressed(MousePressEvent &e);
  void on_mouse_drag(int x, int y);
  void on_mouse_release();
  void on_key_pressed(KeyEvent &e);
  void on_key_typed(KeyEvent &e);
  void register_drag_observer();
  void unregister_drag_observer();

  std::shared_ptr<GraphScene const> scene;
  GraphHighlight highlight;
  std::optional<GraphHighlightStyle> highlight_style;
  LabelTarget hover;
  LabelTarget selection_anchor;
  LabelTarget selection_caret;
  LabelTarget pending_edge;
  LabelTarget context_target;
  Point context_point;
  bool context_point_set = false;
  bool keyboard_navigation = true;
  std::shared_ptr<GraphViewKeyForwarder> key_forwarder;
  std::shared_ptr<GraphViewDragObserver> drag_observer;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  friend class GraphPopupMenu;
  friend class GraphViewDragObserver;
  friend class GraphViewKeyForwarder;
};

}
