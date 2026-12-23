#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/MouseEvent.h>

#include <memory>

namespace tui {
class ScrollPane;
}

namespace tui::laf {

// The look and interactions of a ScrollPane. The pane keeps its viewport, the
// scroll bars and their model wiring (the Swing JScrollPane role); the
// delegate owns the wheel listener that scrolls the pane wherever the pointer
// lands on it -- the viewport background (the view may not cover it) included.
// A bar inside the pane defers its own wheel handler to the pane; a standalone
// bar keeps it. The event bubbles innermost-first, and a call that cannot move
// the viewport leaves the event unconsumed for the pane around this one.
class ScrollPaneUI: public ComponentUI {
  ScrollPane *pane = nullptr;
  MouseWheeledListener mouse_wheel_listener;

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

private:
  void mouse_wheeled(MouseWheelEvent &e);
};

}
