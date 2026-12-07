#include <tui++/ScrollBar.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Component.h>
#include <tui++/Symbols.h>
#include <tui++/event/MouseEvent.h>

namespace tui {

// Drags (and the release that ends them) are retargeted to the component that
// received the press, but a Component dispatches them only to screen
// listeners; see WindowMouseEventDispatcher. This observer is registered on
// the screen while the thumb is dragged and translates nothing: the
// dispatcher already delivers drag coordinates in the press target's (the
// bar's) local space. Defined outside the anonymous namespace so the friend
// declaration in the header (tui::ScrollBarDragObserver) names the same
// class.
class ScrollBarDragObserver final: public EventListener<Event>, public std::enable_shared_from_this<ScrollBarDragObserver> {
  std::weak_ptr<ScrollBar> bar;

public:
  explicit ScrollBarDragObserver(std::weak_ptr<ScrollBar> const &bar) :
      bar(bar) {
  }

  void event_dispatched(Event &e) override {
    if (auto bar = this->bar.lock()) {
      auto from_bar = std::dynamic_pointer_cast<Component>(e.source) == bar;
      if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
        if (from_bar) {
          auto &mouse = static_cast<MouseDragEvent&>(e);
          bar->on_drag(mouse.x, mouse.y);
        }
      } else if (e.id == MousePressEvent::MOUSE_RELEASED and from_bar) {
        bar->on_release();
        bar->unregister_drag_observer();
      }
      return;
    }
    // The bar died while being dragged (window closed): stop observing.
    screen.remove_listener(shared_from_this());
  }
};

ScrollBar::ScrollBar(Orientation orientation) :
    orientation(orientation) {
  // One arrow click scrolls one cell, and a page click ten; the model is in
  // the screen's units, so the text screen's cells are 1 and the graphic
  // screen's are the glyph box.
  this->unit_increment = orientation == Orientation::VERTICAL ? cell_height() : cell_width();
  this->block_increment = 10 * this->unit_increment;

  set_background_color(Color { 42, 44, 52 });
  set_foreground_color(Color { 150, 150, 158 });

  // The model listener only touches the model's own listener list, so it is
  // safe in the constructor; the component listeners below need shared
  // ownership (add_listener reaches the containing window) and are therefore
  // registered in init(). Only the thumb depends on the model, so a value/
  // range change damages the cells the thumb left and the cells it now
  // occupies; repainting the whole bar would drag the fixed track and arrow
  // column into the damage band of a scroll (the viewport's region merges
  // with a full-height bar region, see Screen::add_damage).
  this->model->add_change_listener([this] {
    auto old_thumb = this->last_thumb_rect;
    auto new_thumb = get_thumb_rect();
    this->last_thumb_rect = new_thumb;
    if (old_thumb != new_thumb) {
      repaint(old_thumb);
    }
    repaint(new_thumb);
  });
}

void ScrollBar::init() {
  base::init();
  // The bar reacts to presses on itself; the release ends any drag.
  add_listener([this](MousePressEvent &e) {
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      on_press(e.x, e.y);
      e.consume();
    } else {
      on_release();
    }
  });
  add_listener([this](MouseWheelEvent &e) {
    on_wheel(e.wheel_rotation);
    e.consume();
  });
  // The thumb drag is observed on the screen (see ScrollBarDragObserver), but
  // the window dispatcher retargets a drag to the press target only when the
  // window enables MOUSE_DRAG events. Enabling it here (there is no local
  // listener, so the drag is dispatched to the screen observer only) makes
  // the window forward drags to this bar.
  enable_events(EventType::MOUSE_DRAG);
}

void ScrollBar::register_drag_observer() {
  if (not this->drag_observer) {
    this->drag_observer = std::make_shared<ScrollBarDragObserver>(std::static_pointer_cast<ScrollBar>(shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void ScrollBar::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

// Geometry: one arrow cell at each end, the track between them. The thumb is
// proportional to extent / (maximum - minimum).
static bool is_vertical(Orientation orientation) {
  return orientation == Orientation::VERTICAL;
}

int ScrollBar::cell_width() const {
  return screen.get_text_metrics()->get_char_width('M');
}

int ScrollBar::cell_height() const {
  return screen.get_text_metrics()->get_line_height();
}

namespace {

struct BarGeometry {
  int span;       // track length in screen units
  int thumb_len;  // thumb length in screen units, >= one cell
  int thumb_origin; // thumb start inside the track
  int range;      // maximum - minimum - extent
};

BarGeometry bar_geometry(ScrollBar const &bar, Rectangle const &bounds, int cell) {
  auto model = bar.get_model();
  auto orientation = bar.get_orientation();
  auto length = is_vertical(orientation) ? bounds.height : bounds.width;
  auto range = model->get_maximum() - model->get_minimum() - model->get_extent();
  auto extent = model->get_extent();

  BarGeometry g { };
  g.range = range;
  g.span = std::max(0, length - 2 * cell);
  if (range <= 0 or g.span <= 0) {
    g.thumb_len = g.span;
    g.thumb_origin = 0;
    return g;
  }
  auto value = model->get_value() - model->get_minimum();
  auto scaled = (std::uint64_t(value) * g.span) / range;
  g.thumb_len = std::max(cell, int((std::uint64_t(extent) * (g.span + 1)) / (range + extent)));
  g.thumb_len = std::min(g.thumb_len, g.span);
  g.thumb_origin = std::min(int(scaled), g.span - g.thumb_len);
  return g;
}

}

Rectangle ScrollBar::get_thumb_rect() const {
  auto vertical = is_vertical(this->orientation);
  auto cell = vertical ? cell_height() : cell_width();
  auto g = bar_geometry(*this, get_bounds(), cell);
  if (vertical) {
    return { 0, cell + g.thumb_origin, get_width(), g.thumb_len };
  }
  return { cell + g.thumb_origin, 0, g.thumb_len, get_height() };
}

void ScrollBar::paint(Graphics &g) {
  auto w = get_width();
  auto h = get_height();

  if (auto bg = get_background_color()) {
    g.set_background_color(bg);
    g.fill_rect(0, 0, w, h);
  }

  auto fg = get_foreground_color();
  g.set_foreground_color(fg);

  // Arrow cells. A terminal has no "up"/"down" arrows in ASCII; the caret
  // (^) and the letter (v) it fell back to before have very different visual
  // heights, so use the dedicated arrow glyphs (one cell each) for all four.
  auto cell_w = cell_width();
  auto cell_h = cell_height();
  if (is_vertical(this->orientation)) {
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
  auto thumb = get_thumb_rect();
  if (fg and not thumb.empty()) {
    g.set_background_color(fg);
    g.fill_rect(thumb);
  }

  // Remember where the thumb was painted: the model listener damages this
  // rect plus the new thumb rect, so a resize (whose full repaint skips the
  // listener) still leaves an accurate previous thumb for the next change.
  this->last_thumb_rect = thumb;
}

ScrollBar::DragMode ScrollBar::hit_test(int x, int y, int &grab_offset) const {
  auto vertical = is_vertical(this->orientation);
  auto cell = vertical ? cell_height() : cell_width();
  auto length = vertical ? get_height() : get_width();
  auto pos = vertical ? y : x;

  if (pos < cell) {
    return DragMode::ARROW_DEC;
  }
  if (length >= 2 * cell and pos >= length - cell) {
    return DragMode::ARROW_INC;
  }

  auto g = bar_geometry(*this, get_bounds(), cell);
  if (g.span > 0 and pos >= cell + g.thumb_origin and pos < cell + g.thumb_origin + g.thumb_len) {
    grab_offset = pos - (cell + g.thumb_origin);
    return DragMode::THUMB;
  }
  if (pos < cell + g.thumb_origin) {
    return DragMode::TRACK_DEC;
  }
  return DragMode::TRACK_INC;
}

void ScrollBar::on_press(int x, int y) {
  if (this->on_user_scroll) {
    this->on_user_scroll();
  }
  this->drag_mode = hit_test(x, y, this->grab_offset);
  if (this->drag_mode == DragMode::THUMB) {
    // While the thumb is held, follow the pointer through screen-level drag
    // events (they are retargeted to this bar by the window dispatcher).
    register_drag_observer();
  }
  switch (this->drag_mode) {
  case DragMode::ARROW_DEC:
    this->model->set_value(this->model->get_value() - this->unit_increment);
    break;
  case DragMode::ARROW_INC:
    this->model->set_value(this->model->get_value() + this->unit_increment);
    break;
  case DragMode::TRACK_DEC:
    this->model->set_value(this->model->get_value() - this->block_increment);
    break;
  case DragMode::TRACK_INC:
    this->model->set_value(this->model->get_value() + this->block_increment);
    break;
  default:
    break;
  }
}

void ScrollBar::on_drag(int x, int y) {
  if (this->drag_mode != DragMode::THUMB) {
    return;
  }
  auto vertical = is_vertical(this->orientation);
  auto cell = vertical ? cell_height() : cell_width();
  auto g = bar_geometry(*this, get_bounds(), cell);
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
  auto new_value = this->model->get_minimum() + int((std::uint64_t(value) * g.range + track_len / 2) / track_len);
  this->model->set_value(new_value);
}

void ScrollBar::on_release() {
  this->drag_mode = DragMode::NONE;
  unregister_drag_observer();
}

void ScrollBar::on_wheel(int rotation) {
  if (rotation != 0) {
    this->model->set_value(this->model->get_value() + this->block_increment * rotation);
  }
}

}
