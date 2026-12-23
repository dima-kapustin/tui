#pragma once

#include <tui++/Rectangle.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/graph/GraphNavigation.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace tui {
class KeyEvent;
class Window;
}

namespace tui::graph {
class WindowedGraphView;
}

namespace tui::laf {

// The interactions of a WindowedGraphView. The view keeps the graph,
// placement, window mappings, origin, scroll bars and their model wiring; the
// delegate owns:
//   - the wheel that pans the window by three grid cells a notch, Shift
//     panning horizontally;
//   - the window key forwarder that pans with Alt+Arrow and Page keys and
//     drives the graph-wide node and edge traversal keys while the owned
//     GraphView holds the focus.
class WindowedGraphViewUI: public ComponentUI {
  class KeyForwarder;

  tui::graph::WindowedGraphView *view = nullptr;
  MouseWheeledListener mouse_wheel_listener;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;

public:
  virtual ~WindowedGraphViewUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the view becomes displayable, or
  // when the look-and-feel is installed while the view already has a window.
  void attach_to_window();
  void detach_from_window();

protected:
  virtual void key_pressed(KeyEvent &e);

private:
  void mouse_wheeled(MouseWheelEvent &e);
  std::optional<std::size_t> current_selected_node() const;
  std::optional<std::size_t> edge_target(std::size_t graph_edge, std::size_t graph_node) const;
  std::vector<std::size_t> outgoing_edges(std::size_t graph_node) const;
  bool enter_edge_choice();
  bool cycle_pending_edge(int delta);
  bool follow_pending_edge();
  void collect_selectable_nodes(std::vector<Rectangle> &boxes, std::vector<std::size_t> &nodes) const;
  bool move_selection(GraphDirection direction, bool extend);
  bool select_boundary_node(bool last);
};

}
