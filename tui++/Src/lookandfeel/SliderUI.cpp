#include <tui++/lookandfeel/SliderUI.h>

#include <tui++/Graphics.h>
#include <tui++/Orientation.h>
#include <tui++/Screen.h>
#include <tui++/Slider.h>
#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cstdint>

namespace tui::laf {

// Drags are retargeted to the component that received the press, but a
// component dispatches them only to screen listeners; see
// WindowMouseEventDispatcher. Registered while the thumb is dragged.
class SliderUI::DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
  std::weak_ptr<Slider> slider;

public:
  explicit DragObserver(std::weak_ptr<Slider> const &slider) :
      slider(slider) {
  }

  void event_dispatched(Event &e) override {
    auto slider = this->slider.lock();
    if (not slider) {
      // The slider died while being dragged (window closed): stop observing.
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != slider) {
      return;
    }
    auto ui = slider->get_ui();
    if (not ui) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &drag = static_cast<MouseDragEvent&>(e);
      ui->on_drag(drag.x, drag.y);
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      ui->on_release();
    }
  }
};

// The framework dispatches keys to windows, not to the focus owner, so the
// slider forwards the keys of its own window while it holds the focus.
class SliderUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<Slider> slider;

public:
  explicit KeyForwarder(std::weak_ptr<Slider> const &slider) :
      slider(slider) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto slider = this->slider.lock();
    if (not slider or not slider->is_focus_owner()) {
      return;
    }
    if (auto ui = slider->get_ui()) {
      ui->on_key_pressed(e);
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

SliderUI::~SliderUI() = default;

void SliderUI::install_ui(std::shared_ptr<Component> const &c) {
  this->slider = static_cast<Slider*>(c.get());
  // The track is the component's foreground and the thumb its background:
  // the two colors a Component already carries, so the slider needs no
  // color fields of its own.
  LookAndFeel::install_colors(c.get(), "Slider.ThumbColor", "Slider.TrackColor");

  auto weak_component = std::weak_ptr<Component> { c };
  this->mouse_pressed_listener = forward_to_ui<SliderUI>(weak_component, &SliderUI::mouse_pressed);
  this->model_listener = forward_to_ui<SliderUI>(weak_component, &SliderUI::model_changed);
  this->slider->add_listener(this->mouse_pressed_listener);
  this->slider->get_model()->add_listener(this->model_listener);
  attach_to_window();
}

void SliderUI::uninstall_ui(std::shared_ptr<Component> const &) {
  detach_from_window();
  if (this->slider) {
    this->slider->remove_listener(this->mouse_pressed_listener);
    this->slider->get_model()->remove_listener(this->model_listener);
  }
  unregister_drag_observer();
  this->dragging = false;
  this->last_thumb_rect = { };
  this->slider = nullptr;
}

void SliderUI::attach_to_window() {
  if (not this->slider) {
    return;
  }
  auto window = this->slider->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<Slider> { std::static_pointer_cast<Slider>(this->slider->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void SliderUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void SliderUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &slider = static_cast<Slider const &>(*c);

  if (auto track = c->get_foreground_color()) {
    g.set_foreground_color(track);
    if (slider.get_orientation() == Orientation::VERTICAL) {
      g.draw_vline(slider.get_width() / 2, 0, slider.get_height());
    } else {
      g.draw_hline(0, slider.get_height() / 2, slider.get_width());
    }
  }

  // The thumb is a filled cell in the thumb color; the track color keeps the
  // thumb visible when a theme sets only one of the pair.
  auto thumb = slider.get_thumb_rect();
  auto color = c->get_background_color() ? c->get_background_color() : c->get_foreground_color();
  if (color and not thumb.empty()) {
    g.set_background_color(color);
    g.fill_rect(thumb);
  }

  // The model listener damages this rect and the new one, so a resize (whose
  // full repaint skips the listener) leaves an accurate previous thumb.
  this->last_thumb_rect = thumb;
}

void SliderUI::mouse_pressed(MousePressEvent &e) {
  if (not this->slider) {
    return;
  }
  if (e.id == MousePressEvent::MOUSE_PRESSED) {
    on_press(e.x, e.y);
    e.consume();
  } else {
    on_release();
  }
}

void SliderUI::set_value_from_pointer(int x, int y) {
  auto &slider = *this->slider;
  auto model = slider.get_model();
  auto const range = model->get_maximum_value() - model->get_minimum();
  auto position = 0;
  auto span = 1;
  if (slider.get_orientation() == Orientation::VERTICAL) {
    auto const thumb = slider.cell_height();
    span = std::max(1, slider.get_height() - thumb);
    // The thumb's top edge follows the pointer; distance from the bottom is
    // the model's origin, so the top of the track is the maximum.
    position = std::clamp(span - (y - thumb / 2), 0, span);
  } else {
    auto const thumb = slider.cell_width();
    span = std::max(1, slider.get_width() - thumb);
    position = std::clamp(x - thumb / 2, 0, span);
  }
  auto const value = model->get_minimum() + int((std::int64_t(position) * range + span / 2) / span);
  model->set_value(value);
}

void SliderUI::on_press(int x, int y) {
  this->dragging = true;
  set_value_from_pointer(x, y);
  register_drag_observer();
}

void SliderUI::on_drag(int x, int y) {
  if (this->dragging) {
    set_value_from_pointer(x, y);
  }
}

void SliderUI::on_release() {
  this->dragging = false;
  unregister_drag_observer();
}

void SliderUI::on_key_pressed(KeyEvent &e) {
  if (not this->slider) {
    return;
  }
  auto model = this->slider->get_model();
  auto value = model->get_value();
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
    value = model->get_minimum();
    break;
  case KeyEvent::VK_END:
    value = model->get_maximum_value();
    break;
  default:
    return;
  }
  model->set_value(value);
  e.consume();
}

void SliderUI::register_drag_observer() {
  if (not this->drag_observer and this->slider) {
    this->drag_observer = std::make_shared<DragObserver>(std::weak_ptr<Slider> { std::static_pointer_cast<Slider>(this->slider->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void SliderUI::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void SliderUI::model_changed(ChangeEvent &) {
  if (not this->slider) {
    return;
  }
  auto old_thumb = this->last_thumb_rect;
  auto new_thumb = this->slider->get_thumb_rect();
  this->last_thumb_rect = new_thumb;
  if (old_thumb != new_thumb) {
    this->slider->repaint(old_thumb);
  }
  this->slider->repaint(new_thumb);
}

}
