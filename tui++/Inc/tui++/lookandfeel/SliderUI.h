#pragma once

#include <tui++/Rectangle.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/MouseEvent.h>

#include <functional>
#include <memory>

namespace tui {
class KeyEvent;
class Slider;
class Window;
}

namespace tui::laf {

// The look and feel of a Slider: the track line and the thumb block, the theme
// colors ("Slider.TrackColor", "Slider.ThumbColor"), and the interactions --
// the pointer press and drag that map a track position to a value, the arrow /
// page / Home / End keys while the slider holds the focus, and the thumb
// damage a model change repaints. The slider keeps its model, orientation and
// thumb geometry.
class SliderUI: public ComponentUI {
  class DragObserver;
  class KeyForwarder;

  Slider *slider = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&SliderUI::mouse_pressed, this, std::placeholders::_1);
  ChangeListener model_listener;
  bool dragging = false;
  std::shared_ptr<DragObserver> drag_observer;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  mutable Rectangle last_thumb_rect { };

public:
  virtual ~SliderUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the slider becomes displayable, or
  // when the look-and-feel is installed while the slider already has a window.
  void attach_to_window();
  void detach_from_window();

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void mouse_pressed(MousePressEvent &e);
  void on_press(int x, int y);
  void on_drag(int x, int y);
  void on_release();
  void on_key_pressed(KeyEvent &e);
  void set_value_from_pointer(int x, int y);
  void register_drag_observer();
  void unregister_drag_observer();
  void model_changed();
};

}
