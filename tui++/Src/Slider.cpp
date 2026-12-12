#include <tui++/Slider.h>

#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Window.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SliderUI.h>

#include <algorithm>
#include <cstdint>

namespace tui {

// Drags are retargeted to the component that received the press, but a
// component dispatches them only to screen listeners; see
// WindowMouseEventDispatcher. Defined in the tui namespace so the friend
// declaration in the header names the same class.
class SliderDragObserver final: public EventListener<Event>, public std::enable_shared_from_this<SliderDragObserver> {
  std::weak_ptr<Slider> slider;

public:
  explicit SliderDragObserver(std::weak_ptr<Slider> const &slider) :
      slider(slider) {
  }

  void event_dispatched(Event &e) override {
    if (auto slider = this->slider.lock()) {
      auto from_slider = std::dynamic_pointer_cast<Component>(e.source) == slider;
      if (e.id == MouseDragEvent::MOUSE_DRAGGED and from_slider) {
        auto &drag = static_cast<MouseDragEvent&>(e);
        slider->on_drag(drag.x, drag.y);
      } else if (e.id == MousePressEvent::MOUSE_RELEASED and from_slider) {
        slider->on_release();
        slider->unregister_drag_observer();
      }
      return;
    }
    // The slider died while being dragged (window closed): stop observing.
    screen.remove_listener(shared_from_this());
  }
};

// The framework dispatches keys to windows, not to the focus owner, so the
// slider forwards the keys of its own window while it holds the focus.
class SliderKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<Slider> slider;

public:
  explicit SliderKeyForwarder(std::weak_ptr<Slider> const &slider) :
      slider(slider) {
  }

  void key_pressed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto slider = this->slider.lock(); slider and slider->is_focus_owner()) {
        slider->on_key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

Slider::Slider(int minimum, int maximum) {
  this->model->set_range_properties(minimum, 0, minimum, maximum);

  // Only the thumb depends on the model: a value change damages the cells the
  // thumb left and the cells it now occupies.
  this->model->add_listener([this](ChangeEvent &) {
    auto old_thumb = this->last_thumb_rect;
    auto new_thumb = get_thumb_rect();
    this->last_thumb_rect = new_thumb;
    if (old_thumb != new_thumb) {
      repaint(old_thumb);
    }
    repaint(new_thumb);
  });
}

void Slider::init() {
  base::init();
  update_preferred_size();
  set_focusable(true);
  add_listener([this](MousePressEvent &e) {
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      on_press(e.x, e.y);
      e.consume();
    } else {
      on_release();
    }
  });
  // The window dispatcher retargets a drag to the press target only when the
  // window enables MOUSE_DRAG; the drag itself reaches the screen observer.
  enable_events(EventType::MOUSE_DRAG);
}

void Slider::add_notify() {
  if (auto window = get_containing_window()) {
    this->key_forwarder = std::make_shared<SliderKeyForwarder>(std::static_pointer_cast<Slider>(shared_from_this()));
    window->add_listener(this->key_forwarder);
  }
  base::add_notify();
}

void Slider::remove_notify() {
  if (auto window = get_containing_window(); window and this->key_forwarder) {
    window->remove_listener(this->key_forwarder);
  }
  this->key_forwarder.reset();
  base::remove_notify();
}

std::shared_ptr<laf::ComponentUI> Slider::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

std::shared_ptr<laf::SliderUI> Slider::get_ui() const {
  return std::static_pointer_cast<laf::SliderUI>(this->ui.value());
}

int Slider::cell_width() const {
  return screen.get_text_metrics()->get_char_width('M');
}

int Slider::cell_height() const {
  return screen.get_text_metrics()->get_line_height();
}

void Slider::update_preferred_size() {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto const cell = metrics->get_char_width('M');
  auto const line = metrics->get_line_height();
  if (this->axis == Orientation::VERTICAL) {
    set_preferred_size(Dimension { cell, 10 * line });
  } else {
    set_preferred_size(Dimension { 10 * cell, line });
  }
}

void Slider::set_orientation(Orientation new_orientation) {
  if (this->axis == new_orientation) {
    return;
  }
  this->axis = new_orientation;
  update_preferred_size();
  // The thumb moves to the other axis; the whole track is repainted because
  // the old thumb rect is meaningless in the new orientation.
  revalidate();
  repaint();
}

Rectangle Slider::get_thumb_rect() const {
  auto const range = this->model->get_maximum_value() - this->model->get_minimum();
  auto const origin = this->model->get_value() - this->model->get_minimum();
  // Round like set_value_from_pointer: with a floor here and a round there a
  // one-cell pointer step can move the thumb two cells, because the two round
  // trips disagree on the boundary cells.
  if (this->axis == Orientation::VERTICAL) {
    auto const thumb = cell_height();
    auto const span = std::max(1, get_height() - thumb);
    auto const offset = range > 0 ? int((std::int64_t(origin) * span + range / 2) / range) : 0;
    return { 0, get_height() - thumb - offset, get_width(), thumb };
  }
  auto const thumb = cell_width();
  auto const span = std::max(1, get_width() - thumb);
  auto const offset = range > 0 ? int((std::int64_t(origin) * span + range / 2) / range) : 0;
  return { offset, 0, thumb, get_height() };
}

void Slider::register_drag_observer() {
  if (not this->drag_observer) {
    this->drag_observer = std::make_shared<SliderDragObserver>(std::static_pointer_cast<Slider>(shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void Slider::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void Slider::set_value_from_pointer(int x, int y) {
  auto const range = this->model->get_maximum_value() - this->model->get_minimum();
  auto position = 0;
  auto span = 1;
  if (this->axis == Orientation::VERTICAL) {
    auto const thumb = cell_height();
    span = std::max(1, get_height() - thumb);
    // The thumb's top edge follows the pointer; distance from the bottom is
    // the model's origin, so the top of the track is the maximum.
    position = std::clamp(span - (y - thumb / 2), 0, span);
  } else {
    auto const thumb = cell_width();
    span = std::max(1, get_width() - thumb);
    position = std::clamp(x - thumb / 2, 0, span);
  }
  auto const value = this->model->get_minimum() + int((std::int64_t(position) * range + span / 2) / span);
  this->model->set_value(value);
}

void Slider::on_press(int x, int y) {
  this->dragging = true;
  set_value_from_pointer(x, y);
  register_drag_observer();
}

void Slider::on_drag(int x, int y) {
  if (this->dragging) {
    set_value_from_pointer(x, y);
  }
}

void Slider::on_release() {
  this->dragging = false;
  unregister_drag_observer();
}

void Slider::on_key_pressed(KeyEvent &e) {
  auto value = this->model->get_value();
  switch (e.get_key_code()) {
  case KeyEvent::VK_LEFT:
  case KeyEvent::VK_DOWN:
    value -= 1;
    break;
  case KeyEvent::VK_RIGHT:
  case KeyEvent::VK_UP:
    value += 1;
    break;
  case KeyEvent::VK_PAGE_UP:
    value += 10;
    break;
  case KeyEvent::VK_PAGE_DOWN:
    value -= 10;
    break;
  case KeyEvent::VK_HOME:
    value = this->model->get_minimum();
    break;
  case KeyEvent::VK_END:
    value = this->model->get_maximum_value();
    break;
  default:
    return;
  }
  this->model->set_value(value);
  e.consume();
}

}
