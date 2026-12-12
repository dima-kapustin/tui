#pragma once

#include <tui++/BoundedRangeModel.h>
#include <tui++/Component.h>
#include <tui++/Orientation.h>

#include <memory>

namespace tui {

class KeyEvent;

namespace laf {
class SliderUI;
}

// Observes screen-level drag events while the slider's thumb is dragged (see
// Slider.cpp); declared here so Slider can grant it access.
class SliderDragObserver;
class SliderKeyForwarder;

// A slider: the model's value on a track with a one-cell thumb, horizontal or
// vertical. A press on the track moves the thumb to the pointer and drags it;
// the arrow keys step by one, Page Up/Down by ten, Home/End jump to the ends.
// The range comes from the model and defaults to 0..100. A vertical slider
// fills upwards: its minimum is at the bottom and its maximum at the top.
class Slider: public Component {
  using base = Component;

public:
  explicit Slider(int minimum = 0, int maximum = 100);

  friend class SliderDragObserver;
  friend class SliderKeyForwarder;
  friend class laf::SliderUI;

  std::shared_ptr<laf::SliderUI> get_ui() const;

  std::shared_ptr<BoundedRangeModel> get_model() const {
    return this->model;
  }

  int get_value() const {
    return this->model->get_value();
  }

  void set_value(int value) {
    this->model->set_value(value);
  }

  // The axis the track runs along; HORIZONTAL by default. A vertical slider
  // takes a one-cell-wide, ten-line-tall preferred size.
  void set_orientation(Orientation orientation);
  Orientation get_orientation() const {
    return this->axis;
  }

  // The thumb in local coordinates, as the UI painted it last.
  Rectangle get_thumb_rect() const;

protected:
  void init() override;
  void add_notify() override;
  void remove_notify() override;

  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  void set_value_from_pointer(int x, int y);
  void on_press(int x, int y);
  void on_drag(int x, int y);
  void on_release();
  void on_key_pressed(KeyEvent &e);
  void register_drag_observer();
  void unregister_drag_observer();
  int cell_width() const;
  int cell_height() const;
  void update_preferred_size();

  std::shared_ptr<DefaultBoundedRangeModel> model = std::make_shared<DefaultBoundedRangeModel>();
  Orientation axis = Orientation::HORIZONTAL;
  bool dragging = false;
  std::shared_ptr<EventListener<Event>> drag_observer;
  std::shared_ptr<EventListener<KeyEvent>> key_forwarder;
  mutable Rectangle last_thumb_rect { };
};

}
