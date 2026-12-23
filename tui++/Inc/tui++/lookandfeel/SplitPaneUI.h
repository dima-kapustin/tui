#pragma once

#include <tui++/event/MouseEvent.h>
#include <tui++/event/PropertyChangeEvent.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <functional>
#include <memory>

namespace tui {
class Component;
class Panel;
class SplitPane;
}

namespace tui::laf {

// Paints a SplitPane and handles its interactions: the face behind the panes,
// the divider drag and one-touch arrows, and the press that moves focus into a
// pane. Each pane's own border paints the frame; this delegate installs the
// theme pane border on a pane that has none or still carries a theme border,
// and repaints the frame strips when the focus owner moves between the panes.
class SplitPaneUI: public ComponentUI {
  class DragObserver;
  class FocusObserver;

  SplitPane *split_pane = nullptr;
  PropertyChangeListener focus_listener;
  bool focus_listening = false;
  MousePressedListener mouse_pressed_listener = std::bind(&SplitPaneUI::mouse_pressed, this, std::placeholders::_1);
  MousePressedListener mouse_released_listener = std::bind(&SplitPaneUI::mouse_released, this, std::placeholders::_1);
  bool dragging = false;
  int grab_offset = 0;
  std::shared_ptr<DragObserver> drag_observer;
  std::shared_ptr<FocusObserver> focus_observer;

public:
  virtual ~SplitPaneUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Draws the one-touch arrows for the pane's current state. The split calls
  // it after the divider when it is rendered, or after the children when it is
  // hidden, so an arrow on a pane border is not painted over.
  void paint_one_touch(Graphics &g, SplitPane const &pane) const;

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void install_pane_borders();
  void install_listeners();
  void uninstall_listeners();
  void mouse_pressed(MousePressEvent &e);
  void mouse_released(MousePressEvent &e);
  bool on_press(int x, int y);
  void drag_to(int x, int y);
  void end_drag();
  void register_drag_observer();
  void unregister_drag_observer();
  void focus_pane_at(int x, int y);
  void focus_pane(std::shared_ptr<Panel> const &pane, std::shared_ptr<Component> const &clicked);
  void pane_pressed(std::shared_ptr<Component> const &source);
  void repaint_pane_frames();
};

}
