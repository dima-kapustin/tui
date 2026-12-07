#include <tui++/ToolTipManager.h>

#include <tui++/BorderLayout.h>
#include <tui++/Component.h>
#include <tui++/PopupWindow.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/ToolTip.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <utility>

namespace tui {

void ToolTipManager::register_component(std::shared_ptr<Component> const &c) {
  if (not c or c->get_tool_tip_text().empty()) {
    return;
  }

  c->add_listener(std::static_pointer_cast<EventListener<MouseOverEvent>>(single));
  single->ensure_screen_listener();
}

void ToolTipManager::unregister_component(std::shared_ptr<Component> const &c) {
  if (not c) {
    return;
  }

  c->remove_listener(std::static_pointer_cast<EventListener<MouseOverEvent>>(single));

  if (single->pending_component.lock() == c) {
    single->pending_component.reset();
    single->show_timer.stop();
  }
  if (single->tip_component.lock() == c) {
    single->hide_tip();
  }
}

void ToolTipManager::set_initial_delay(std::chrono::milliseconds delay) {
  single->initial_delay = delay;
  single->show_timer.set_period(delay);
}

std::shared_ptr<Window> ToolTipManager::get_tool_tip_window() const {
  return this->tip_window;
}

void ToolTipManager::ensure_screen_listener() {
  // The manager may be reached before the terminal constructed its screen;
  // the first component that asks for a tooltip is the first point that is
  // safe to register at. The listener stays registered: it observes presses
  // and wheels for the lifetime of the application.
  if (not this->screen_listener_registered) {
    this->screen_listener_registered = true;
    screen.add_listener(EventType::MOUSE_PRESS | EventType::MOUSE_WHEEL, std::static_pointer_cast<EventListener<Event>>(shared_from_this()));
  }
}

void ToolTipManager::mouse_entered(MouseOverEvent &e) {
  auto component = std::dynamic_pointer_cast<Component>(e.source);
  if (not component) {
    return;
  }

  if (this->tip_window and this->tip_window->is_showing() and this->tip_component.lock() == component) {
    return;
  }

  this->hide_tip();
  this->pending_component = component;
  this->pending_point = convert_point_to_screen(e.x, e.y, component);
  this->show_timer.start();
}

void ToolTipManager::mouse_exited(MouseOverEvent &e) {
  auto component = std::dynamic_pointer_cast<Component>(e.source);
  if (not component) {
    return;
  }

  if (this->pending_component.lock() == component) {
    this->pending_component.reset();
    this->show_timer.stop();
  }
  if (this->tip_component.lock() == component) {
    this->hide_tip();
  }
}

void ToolTipManager::event_dispatched(Event &e) {
  if (e.id != MousePressEvent::MOUSE_PRESSED and e.id != MouseWheelEvent::MOUSE_WHEEL) {
    return;
  }

  this->pending_component.reset();
  this->show_timer.stop();
  this->hide_tip();
}

void ToolTipManager::show_tip() {
  this->show_timer.stop();

  auto component = this->pending_component.lock();
  this->pending_component.reset();
  if (not component or not component->is_showing()) {
    return;
  }

  auto const &text = component->get_tool_tip_text();
  if (text.empty()) {
    return;
  }

  auto owner = component->get_containing_window();
  if (not owner) {
    return;
  }

  auto tip = make_component<ToolTip>();
  tip->set_tip_text(text);

  auto window = make_component<PopupWindow>(owner);
  window->set_mouse_transparent(true);
  window->set_shadow(laf::LookAndFeel::get<std::optional<Shadow>>("ToolTip.Shadow"));
  window->add(tip, BorderLayout::CENTER);
  window->pack();

  // Place the tip one cell right and one row below the pointer; flip it to
  // the left/above when it would leave the screen, and clamp what still does
  // not fit (a tip wider than the screen is clipped by the terminal).
  auto metrics = screen.get_text_metrics();
  auto offset = Point { metrics->get_char_width(U'M'), metrics->get_line_height() };
  auto screen_size = screen.get_size();
  auto size = window->get_size();
  auto x = this->pending_point.x + offset.x;
  auto y = this->pending_point.y + offset.y;
  if (x + size.width > screen_size.width) {
    x = this->pending_point.x - size.width;
  }
  if (y + size.height > screen_size.height) {
    y = this->pending_point.y - size.height;
  }
  x = std::clamp(x, 0, std::max(0, screen_size.width - size.width));
  y = std::clamp(y, 0, std::max(0, screen_size.height - size.height));

  window->set_location(x, y);
  window->set_visible(true);

  this->tip_component = component;
  this->tip_window = window;
}

void ToolTipManager::hide_tip() {
  if (auto window = std::exchange(this->tip_window, nullptr)) {
    window->set_visible(false);
  }
  this->tip_component.reset();
}

}
