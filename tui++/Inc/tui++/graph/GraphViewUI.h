#pragma once

#include <tui++/Color.h>
#include <tui++/Stroke.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphNavigation.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace tui {
class Graphics;
class GraphView;
class KeyEvent;
class Window;
struct GraphScene;
struct GraphSceneEdge;
struct GraphSceneNode;
}

namespace tui::laf {

// Text look and interactions of a GraphView. Node boxes and labels are drawn
// in cells, and every edge route is merged into one glyph grid so shared cells
// resolve to the right box-drawing junction (`┼`, `├`, ...); the scene
// coordinates are grid units, one per text cell. The delegate also owns:
//   - the hover target the pointer drives over shortened labels;
//   - the press and drag selection with its screen drag observer;
//   - the context target and the focus request on press;
//   - the traversal, copy and select-all keys forwarded from the window.
// The view keeps the scene, selection, pending edge, hover target and context
// point.
class GraphViewUI: public ComponentUI {
  class KeyForwarder;
  class DragObserver;

  GraphView *view = nullptr;
  MouseMovedListener mouse_moved_listener;
  MouseOveredListener mouse_overed_listener;
  MousePressedListener mouse_pressed_listener;
  MousePressedListener mouse_released_listener;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  std::shared_ptr<DragObserver> drag_observer;

public:
  virtual ~GraphViewUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the view becomes displayable, or
  // when the look-and-feel is installed while the view already has a window.
  void attach_to_window();
  void detach_from_window();

  // Drops the press-time drag observer; a scene swap cancels an in-flight drag.
  void unregister_drag_observer();

  std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

public:
  struct Colors {
    Color background;
    Color foreground;
    Color node_border;
    Color node_background;
    Color node_foreground;
    Color edge;
    Color edge_overlap;
    Color ellipsis;
    Color hover_background;
    Color hover_border;
    Color edge_label_background;
    Color selection_background;
    Color selection_foreground;
    std::array<std::optional<Color>, 8> palette;
    Color cluster_background;
    Color cluster_border;
    Color cluster_foreground;
  };

  struct NodeLook {
    Stroke border_stroke = Stroke::LIGHT;
    Color border;
    Color background;
    Color foreground;
  };

  struct EdgeLook {
    Stroke stroke = Stroke::LIGHT;
    Color color;
    Color label_background;
    Color label_foreground;
    bool highlighted = false;
    bool dimmed = false;
  };

protected:
  Colors get_colors(Component const &c) const;
  GraphHighlightStyle get_highlight_style(Component const &c) const;

  static Color node_border_color(GraphSceneNode const &node, Colors const &colors);
  static Color node_background_color(GraphSceneNode const &node, Colors const &colors);
  static Color node_foreground_color(GraphSceneNode const &node, Colors const &colors);
  static Color edge_color(GraphSceneEdge const &edge, Colors const &colors);

  NodeLook node_look(GraphView const &view, GraphSceneNode const &node, std::size_t index,
                     Colors const &colors, GraphHighlightStyle const &highlight) const;
  EdgeLook edge_look(GraphView const &view, GraphSceneEdge const &edge, std::size_t index,
                     Colors const &colors, GraphHighlightStyle const &highlight) const;

  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

  // The view's interactions, installed on the view from install_ui.
  virtual void key_pressed(KeyEvent &e);
  virtual void key_typed(KeyEvent &e);
  // Pointer tracking over the scene:
  //   - a move sets the hover target to the label under the pointer;
  //   - leaving the view clears it;
  //   - a press records the context target and focuses the view, then selects
  //     the label under it and registers the drag observer for the drags the
  //     window dispatcher delivers to screen listeners, not components.
  virtual void mouse_moved(MouseMoveEvent &e);
  virtual void mouse_overed(MouseOverEvent &e);
  virtual void mouse_pressed(MousePressEvent &e);
  virtual void mouse_released(MousePressEvent &e);

  void mouse_drag(int x, int y);
  void mouse_release();
  void register_drag_observer();

private:
  std::optional<std::size_t> current_selected_node() const;
  std::vector<std::size_t> outgoing_edges(GraphScene const &scene, std::size_t node) const;
  bool navigate_node(GraphDirection direction, bool extend);
  bool select_boundary_node(bool last);
  bool enter_edge_choice();
  bool cycle_pending_edge(int delta);
  bool follow_pending_edge();
};

}
