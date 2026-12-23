#include <tui++/ScrollBar.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Component.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/ScrollBarUI.h>

#include <algorithm>
#include <cstdint>

namespace tui {

ScrollBar::ScrollBar(Orientation orientation) :
    orientation(orientation) {
  // One arrow click scrolls one cell, and a page click ten; the model is in
  // the screen's units, so the text screen's cells are 1 and the graphic
  // screen's are the glyph box.
  this->unit_increment = orientation == Orientation::VERTICAL ? cell_height() : cell_width();
  this->block_increment = 10 * this->unit_increment;
}

void ScrollBar::init() {
  base::init();
  // The thumb drag is observed on the screen by the look-and-feel (see
  // ScrollBarUI), but the window dispatcher retargets a drag to the press
  // target only when the window enables MOUSE_DRAG events. Enabling it here
  // makes the window forward drags to this bar.
  enable_events(EventType::MOUSE_DRAG);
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

ScrollBar::BarGeometry ScrollBar::get_bar_geometry() const {
  auto model = get_model();
  auto orientation = get_orientation();
  auto vertical = is_vertical(orientation);
  auto length = vertical ? get_height() : get_width();
  auto cell = vertical ? cell_height() : cell_width();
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

Rectangle ScrollBar::get_thumb_rect() const {
  auto vertical = is_vertical(this->orientation);
  auto cell = vertical ? cell_height() : cell_width();
  auto g = get_bar_geometry();
  if (vertical) {
    return { 0, cell + g.thumb_origin, get_width(), g.thumb_len };
  }
  return { cell + g.thumb_origin, 0, g.thumb_len, get_height() };
}

std::shared_ptr<laf::ScrollBarUI> ScrollBar::get_ui() const {
  return std::static_pointer_cast<laf::ScrollBarUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> ScrollBar::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
