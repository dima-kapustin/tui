#pragma once

// The look-and-feel delegate for MarkdownView: it paints the measured lines,
// links, quote bars, role/callout boxes, images and the text selection,
// applies the MarkdownView theme, owns the autoscroll policy, and handles the
// view's interactions -- the mouse press, click, hover and selection drag, the
// link hits and the keyboard selection, scroll and clipboard keys. The view
// keeps the document, the selection, the context point and the layout.

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <functional>
#include <memory>

namespace tui {
class Graphics;
class MarkdownView;
class Window;
}

namespace tui::laf {

class MarkdownViewUI: public ComponentUI {
  class KeyForwarder;
  class DragObserver;

  ChangeListener change_listener;
  MousePressedListener mouse_pressed_listener;
  MousePressedListener mouse_released_listener;
  MouseClickedListener mouse_clicked_listener;
  MouseMovedListener mouse_moved_listener;
  MouseOveredListener mouse_overed_listener;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  std::shared_ptr<DragObserver> drag_observer;
  // The position seen on the previous state change; the first event after
  // install only records it, so a fresh delegate does not read a programmatic
  // clamp as the user scrolling up.
  int last_position = 0;
  bool has_last_position = false;
  bool auto_scroll_was_on = false;

public:
  virtual ~MarkdownViewUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the view becomes displayable, or
  // when the look-and-feel is installed while the view already has a window.
  void attach_to_window();
  void detach_from_window();

protected:
  MarkdownView *view = nullptr;

  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

  // Applies the autoscroll policy to one state change. A look-and-feel that
  // wants a different policy overrides this; follow_tail() and
  // stop_following() change the view's active state.
  virtual void state_changed(ChangeEvent &e);
  void follow_tail();
  void stop_following();

  // The view's interactions, installed on the view from install_ui.
  virtual void key_pressed(KeyEvent &e);
  virtual void key_typed(KeyEvent &e);
  // A Ctrl+press on a link activates it; in CLICK mode the press records the
  // link and the click that follows activates it if no drag occurred. A left
  // press also anchors a text selection and registers the observer that
  // receives the drags, because the window dispatcher delivers drags to screen
  // listeners, not components.
  virtual void mouse_pressed(MousePressEvent &e);
  virtual void mouse_released(MousePressEvent &e);
  virtual void mouse_clicked(MouseClickEvent &e);
  virtual void mouse_moved(MouseMoveEvent &e);
  virtual void mouse_overed(MouseOverEvent &e);

  // The drag/release that follow a press, delivered through the screen's
  // listener because a Component does not receive MOUSE_DRAG itself.
  void mouse_drag(int x, int y);
  void mouse_release();
  void register_drag_observer();
  void unregister_drag_observer();
};

}
