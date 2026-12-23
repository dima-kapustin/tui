#pragma once

#include <tui++/Rectangle.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/MouseEvent.h>

#include <functional>
#include <memory>

namespace tui {
class ScrollBar;
}

namespace tui::laf {

// The look and feel of a ScrollBar: the track, the arrow cells at each end and
// the proportional thumb, the theme colors, and the interactions -- the press
// that steps an arrow or pages the track, the thumb drag, the wheel when the
// bar stands alone, and the thumb damage a model change repaints. The bar
// keeps its model, orientation, increments and thumb geometry.
class ScrollBarUI: public ComponentUI {
  class DragObserver;

  enum class DragMode {
    NONE,
    ARROW_DEC, // the "up/left" arrow
    ARROW_INC, // the "down/right" arrow
    THUMB,
    TRACK_DEC,
    TRACK_INC
  };

  ScrollBar *scroll_bar = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&ScrollBarUI::mouse_pressed, this, std::placeholders::_1);
  MouseWheeledListener mouse_wheeled_listener = std::bind(&ScrollBarUI::mouse_wheeled, this, std::placeholders::_1);
  ChangeListener model_listener;
  DragMode drag_mode = DragMode::NONE;
  int grab_offset = 0; // drag anchor: pointer offset inside the thumb
  std::shared_ptr<DragObserver> drag_observer;
  mutable Rectangle last_thumb_rect { };

public:
  virtual ~ScrollBarUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void mouse_pressed(MousePressEvent &e);
  void mouse_wheeled(MouseWheelEvent &e);
  // The drag mode at (x, y); when the thumb is hit, `grab_offset` receives
  // the pointer's offset inside the thumb.
  DragMode hit_test(int x, int y, int &grab_offset) const;
  void on_press(int x, int y);
  void on_drag(int x, int y);
  void on_release();
  void on_wheel(int rotation);
  void register_drag_observer();
  void unregister_drag_observer();
  void model_changed();
};

}
