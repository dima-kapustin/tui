#pragma once

#include <tui++/Event.h>
#include <tui++/Point.h>
#include <tui++/Timer.h>

#include <chrono>
#include <memory>

namespace tui {

class Component;
class PopupWindow;
class ToolTip;
class Window;

// ToolTipManager - the one tooltip window the screen shows at a time, for the
// component the pointer rests on. A component registers by setting its
// ToolTipText; the manager listens for the enter/exit events a hovered
// component produces, waits out the initial delay and places a ToolTip popup
// next to the pointer.
//
//   - the show delay is set_initial_delay (750 ms by default), shared by every
//     component;
//   - a tip is dismissed by the pointer leaving its component and by any
//     mouse press or wheel, so it never holds input;
//   - the tip's window is mouse-transparent: the press that dismisses it
//     reaches the component beneath.
class ToolTipManager: public std::enable_shared_from_this<ToolTipManager>, public EventListener<MouseOverEvent>, public EventListener<Event> {
  std::chrono::milliseconds initial_delay { 750 };

  std::weak_ptr<Component> pending_component;
  Point pending_point;

  std::weak_ptr<Component> tip_component;
  std::shared_ptr<PopupWindow> tip_window;

  Timer show_timer { initial_delay, [this] { show_tip(); } };
  bool screen_listener_registered = false;

  void ensure_screen_listener();
  void show_tip();
  void hide_tip();

public:
  static inline std::shared_ptr<ToolTipManager> single = std::make_shared<ToolTipManager>();

  static void register_component(std::shared_ptr<Component> const &c);
  static void unregister_component(std::shared_ptr<Component> const &c);

  // The delay before a hovered component's tooltip appears.
  static void set_initial_delay(std::chrono::milliseconds delay);

  // The window the showing tooltip lives in, or null while none is shown.
  std::shared_ptr<Window> get_tool_tip_window() const;

public:
  virtual void mouse_entered(MouseOverEvent &e) override;
  virtual void mouse_exited(MouseOverEvent &e) override;
  virtual void event_dispatched(Event &e) override;
};

}
