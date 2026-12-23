#include <tui++/lookandfeel/ScrollBarUI.h>

#include <tui++/Graphics.h>
#include <tui++/ScrollBar.h>
#include <tui++/Screen.h>
#include <tui++/Symbols.h>
#include <tui++/event/EventListener.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cstdint>

namespace tui::laf {

// Drags (and the release that ends them) are retargeted to the component that
// received the press, but a Component dispatches them only to screen
// listeners; see WindowMouseEventDispatcher. Registered on the screen while
// the thumb is dragged; the dispatcher already delivers drag coordinates in
// the press target's (the bar's) local space.
class ScrollBarUI::DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
  std::weak_ptr<ScrollBar> bar;

public:
  explicit DragObserver(std::weak_ptr<ScrollBar> const &bar) :
      bar(bar) {
  }

  void event_dispatched(Event &e) override {
    auto bar = this->bar.lock();
    if (not bar) {
      // The bar died while being dragged (window closed): stop observing.
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != bar) {
      return;
    }
    auto ui = bar->get_ui();
    if (not ui) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &mouse = static_cast<MouseDragEvent&>(e);
      ui->on_drag(mouse.x, mouse.y);
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      ui->on_release();
    }
  }
};

ScrollBarUI::~ScrollBarUI() = default;

void ScrollBarUI::install_ui(std::shared_ptr<Component> const &c) {
  this->scroll_bar = static_cast<ScrollBar*>(c.get());
  LookAndFeel::install_colors(c.get(), "ScrollBar.BackgroundColor", "ScrollBar.ForegroundColor");

  auto weak_component = std::weak_ptr<Component> { c };
  this->mouse_pressed_listener = forward_to_ui<ScrollBarUI>(weak_component, &ScrollBarUI::mouse_pressed);
  this->mouse_wheeled_listener = forward_to_ui<ScrollBarUI>(weak_component, &ScrollBarUI::mouse_wheeled);
  this->model_listener = forward_to_ui<ScrollBarUI>(weak_component, &ScrollBarUI::model_changed);
  this->scroll_bar->add_listener(this->mouse_pressed_listener);
  this->scroll_bar->add_listener(this->mouse_wheeled_listener);
  this->scroll_bar->get_model()->add_listener(this->model_listener);
}

void ScrollBarUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  if (this->scroll_bar) {
    this->scroll_bar->remove_listener(this->mouse_pressed_listener);
    this->scroll_bar->remove_listener(this->mouse_wheeled_listener);
    this->scroll_bar->get_model()->remove_listener(this->model_listener);
  }
  unregister_drag_observer();
  this->drag_mode = DragMode::NONE;
  this->grab_offset = 0;
  this->last_thumb_rect = { };
  this->scroll_bar = nullptr;
  ComponentUI::uninstall_ui(c);
}

void ScrollBarUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &bar = static_cast<ScrollBar const &>(*c);
  auto w = bar.get_width();
  auto h = bar.get_height();

  if (auto bg = c->get_background_color()) {
    g.set_background_color(bg);
    g.fill_rect(0, 0, w, h);
  }

  auto fg = c->get_foreground_color();
  g.set_foreground_color(fg);

  // Arrow cells. A terminal has no "up"/"down" arrows in ASCII; the caret
  // (^) and the letter (v) it fell back to before have very different visual
  // heights, so use the dedicated arrow glyphs (one cell each) for all four.
  auto cell_w = bar.cell_width();
  auto cell_h = bar.cell_height();
  if (bar.get_orientation() == Orientation::VERTICAL) {
    if (h >= cell_h) {
      g.draw_char(Symbols::ARROW_UP, 0, 0);
    }
    if (h >= 2 * cell_h) {
      g.draw_char(Symbols::ARROW_DOWN, 0, h - cell_h);
    }
  } else {
    if (w >= cell_w) {
      g.draw_char(Symbols::ARROW_LEFT, 0, 0);
    }
    if (w >= 2 * cell_w) {
      g.draw_char(Symbols::ARROW_RIGHT, w - cell_w, 0);
    }
  }

  // The thumb is a solid block in the foreground color. Filling with the
  // foreground as the background paints the same block on both screens --
  // cells on the text screen, pixels on the graphic screen -- and replaces
  // the INVERSE space cells the text-only version needed (the sixel graphics
  // ignores attributes).
  auto thumb = bar.get_thumb_rect();
  if (fg and not thumb.empty()) {
    g.set_background_color(fg);
    g.fill_rect(thumb);
  }

  // Remember where the thumb was painted: the model listener damages this
  // rect plus the new thumb rect, so a resize (whose full repaint skips the
  // listener) still leaves an accurate previous thumb for the next change.
  this->last_thumb_rect = thumb;
}

void ScrollBarUI::mouse_pressed(MousePressEvent &e) {
  if (not this->scroll_bar) {
    return;
  }
  if (e.id == MousePressEvent::MOUSE_PRESSED) {
    on_press(e.x, e.y);
    e.consume();
  } else {
    on_release();
  }
}

void ScrollBarUI::mouse_wheeled(MouseWheelEvent &e) {
  if (not this->scroll_bar) {
    return;
  }
  // A bar inside a scroll pane leaves the wheel to the pane (three units a
  // notch, Shift for horizontal and the lazy-view hook); the bar's own block
  // step applies only when it is standalone.
  for (auto ancestor = this->scroll_bar->get_parent(); ancestor; ancestor = ancestor->get_parent()) {
    if (ancestor->is_event_enabled(EventType::MOUSE_WHEEL)) {
      return;
    }
  }
  on_wheel(e.wheel_rotation);
  e.consume();
}

ScrollBarUI::DragMode ScrollBarUI::hit_test(int x, int y, int &grab_offset) const {
  auto const &bar = *this->scroll_bar;
  auto vertical = bar.get_orientation() == Orientation::VERTICAL;
  auto cell = vertical ? bar.cell_height() : bar.cell_width();
  auto length = vertical ? bar.get_height() : bar.get_width();
  auto pos = vertical ? y : x;

  if (pos < cell) {
    return DragMode::ARROW_DEC;
  }
  if (length >= 2 * cell and pos >= length - cell) {
    return DragMode::ARROW_INC;
  }

  auto g = bar.get_bar_geometry();
  if (g.span > 0 and pos >= cell + g.thumb_origin and pos < cell + g.thumb_origin + g.thumb_len) {
    grab_offset = pos - (cell + g.thumb_origin);
    return DragMode::THUMB;
  }
  if (pos < cell + g.thumb_origin) {
    return DragMode::TRACK_DEC;
  }
  return DragMode::TRACK_INC;
}

void ScrollBarUI::on_press(int x, int y) {
  auto &bar = *this->scroll_bar;
  this->drag_mode = hit_test(x, y, this->grab_offset);
  if (this->drag_mode == DragMode::THUMB) {
    // While the thumb is held, follow the pointer through screen-level drag
    // events (they are retargeted to this bar by the window dispatcher).
    register_drag_observer();
  }
  switch (this->drag_mode) {
  case DragMode::ARROW_DEC:
    bar.set_value(bar.get_value() - bar.get_unit_increment());
    break;
  case DragMode::ARROW_INC:
    bar.set_value(bar.get_value() + bar.get_unit_increment());
    break;
  case DragMode::TRACK_DEC:
    bar.set_value(bar.get_value() - bar.get_block_increment());
    break;
  case DragMode::TRACK_INC:
    bar.set_value(bar.get_value() + bar.get_block_increment());
    break;
  default:
    break;
  }
}

void ScrollBarUI::on_drag(int x, int y) {
  if (not this->scroll_bar or this->drag_mode != DragMode::THUMB) {
    return;
  }
  auto const &bar = *this->scroll_bar;
  auto vertical = bar.get_orientation() == Orientation::VERTICAL;
  auto cell = vertical ? bar.cell_height() : bar.cell_width();
  auto g = bar.get_bar_geometry();
  if (g.range <= 0 or g.span <= 0) {
    return;
  }
  auto pos = vertical ? y : x;
  auto track_origin = cell;
  auto track_len = g.span - g.thumb_len;
  if (track_len <= 0) {
    return;
  }
  auto value = pos - track_origin - this->grab_offset;
  value = std::clamp(value, 0, track_len);
  auto model = bar.get_model();
  auto new_value = model->get_minimum() + int((std::uint64_t(value) * g.range + track_len / 2) / track_len);
  model->set_value(new_value);
}

void ScrollBarUI::on_release() {
  this->drag_mode = DragMode::NONE;
  unregister_drag_observer();
}

void ScrollBarUI::on_wheel(int rotation) {
  if (rotation != 0 and this->scroll_bar) {
    this->scroll_bar->set_value(this->scroll_bar->get_value() + this->scroll_bar->get_block_increment() * rotation);
  }
}

void ScrollBarUI::register_drag_observer() {
  if (not this->drag_observer and this->scroll_bar) {
    this->drag_observer = std::make_shared<DragObserver>(std::weak_ptr<ScrollBar> { std::static_pointer_cast<ScrollBar>(this->scroll_bar->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void ScrollBarUI::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void ScrollBarUI::model_changed(ChangeEvent &) {
  if (not this->scroll_bar) {
    return;
  }
  auto old_thumb = this->last_thumb_rect;
  auto new_thumb = this->scroll_bar->get_thumb_rect();
  this->last_thumb_rect = new_thumb;
  if (old_thumb != new_thumb) {
    this->scroll_bar->repaint(old_thumb);
  }
  this->scroll_bar->repaint(new_thumb);
}

}
