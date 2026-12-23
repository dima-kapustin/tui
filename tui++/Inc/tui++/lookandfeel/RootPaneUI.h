#pragma once

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/Rectangle.h>

#include <tui++/event/MouseEvent.h>

#include <functional>
#include <string>

namespace tui {
class RootPane;
class Window;
}

namespace tui::laf {

class LazyActionMap;

// The root pane's delegate: the keyboard behavior that belongs to the window
// as a whole (the default button's Enter) and the window chrome -- the title
// embedded in the top border row, the close and maximize controls and the
// corner grow grip.
//
// The chrome's look is entirely theme data (RootPane.Title/Control/Close/
// Maximize/Grip), and its metrics live in RootPane::get_content_insets and
// RootPane::get_title_metrics so the content panes start below the same strip
// the chrome paints over.
//
// The delegate is also the window's pointer-gesture handler: a press on a
// control closes or maximizes, a press on the title starts a move (restoring a
// maximized window on the first drag), and a press on a border edge resizes.
class RootPaneUI: public ComponentUI {
  RootPane *root_pane = nullptr;

  // The chrome as one paint or press sees it: the rects the glyphs occupy and
  // the measured strings. All theme-derived values are resolved here, so the
  // painter and the hit test cannot disagree.
  struct Chrome {
    Rectangle strip;
    Rectangle title_area;
    Rectangle close_box;
    Rectangle maximize_box;
    Rectangle grip;
    std::string close_glyph;
    std::string maximize_glyph;
    std::string grip_glyph;
    Insets border;
    int line_height = 0;
    int control_padding = 0;
    int title_padding = 0;
  };

  enum class Control {
    NONE,
    CLOSE,
    MAXIMIZE
  };

  enum class Drag {
    NONE,
    MOVE,
    RESIZE,
    CONTROL
  };

  Drag drag = Drag::NONE;
  Control pressed_control = Control::NONE;
  Rectangle pressed_box;
  Point drag_origin { };      // the press/last restore, in screen coordinates
  Point window_origin { };    // the window location at the press
  Dimension window_size { };  // the window size at the press
  Dimension minimum_size { };
  Dimension maximum_size { };
  int resize_edges = 0;

  std::function<void(MousePressEvent &)> mouse_press_listener;

  // The window this gesture captured the pointer for (see
  // Screen::set_mouse_capture); the gesture releases the capture when it ends.
  std::weak_ptr<Window> captured_window;

  // A drag is dispatched to the press target's screen listeners only (the
  // component event set has no drag event), so the gesture observes the screen
  // while it is in progress, exactly as SplitPane and the scroll bars do.
  class DragObserver;
  std::shared_ptr<DragObserver> drag_observer;

public:
  virtual ~RootPaneUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;

  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Paints the chrome over the root pane: the title text, the close and
  // maximize controls and the corner grip. Called by RootPane::paint after the
  // pane's border and children, so the chrome sits in the top border row.
  void paint_chrome(Graphics &g, RootPane const &root_pane) const;

  // Paints the window's attention flash over the root pane, after the chrome:
  // a tint of the whole window towards the window's "Window.FlashColor"
  // while it is lit (see Window::flash). Called by RootPane::paint.
  void paint_flash(Graphics &g, RootPane const &root_pane) const;

protected:
  virtual void install_keyboard_actions();

  static void load_action_map(LazyActionMap &map);

private:
  Chrome chrome(RootPane const &root_pane) const;
  int edges_at(RootPane const &root_pane, int x, int y) const;

  void start_listening_for_drags();
  void stop_listening_for_drags();
  void cancel_drag();

  void on_mouse_press(MousePressEvent &e);
  void on_mouse_release(MousePressEvent &e);
  void mouse_pressed(MousePressEvent &e);
  void on_mouse_drag(MouseDragEvent &e);
};

}
