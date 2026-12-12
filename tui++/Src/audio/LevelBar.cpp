#include <tui++/audio/LevelBar.h>

#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <tui++/lookandfeel/LevelBarUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>

namespace tui {

LevelBar::LevelBar(Orientation orientation) :
    axis(orientation) {
}

void LevelBar::init() {
  base::init();
  update_preferred_size();
}

std::shared_ptr<laf::ComponentUI> LevelBar::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

std::shared_ptr<laf::LevelBarUI> LevelBar::get_ui() const {
  return std::static_pointer_cast<laf::LevelBarUI>(this->ui.value());
}

void LevelBar::set_orientation(Orientation new_orientation) {
  if (this->axis == new_orientation) {
    return;
  }
  this->axis = new_orientation;
  update_preferred_size();
  // The fill runs along the other axis now, so the whole bar repaints even
  // when the rounded extent happens to match.
  revalidate();
  repaint();
}

void LevelBar::set_level(double new_level) {
  auto const clamped = std::clamp(new_level, 0.0, 1.0);
  auto const old_extent = fill_extent(this->level);
  this->level = clamped;
  if (fill_extent(this->level) != old_extent) {
    repaint();
  }
}

int LevelBar::fill_extent(double value) const {
  auto const length =
      this->axis == Orientation::VERTICAL ? get_height() : get_width();
  if (length <= 0) {
    return 0;
  }
  return int(std::lround(std::clamp(value, 0.0, 1.0) * length));
}

void LevelBar::update_preferred_size() {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto const cell_width = metrics->get_char_width('M');
  auto const line_height = metrics->get_line_height();
  if (this->axis == Orientation::VERTICAL) {
    set_preferred_size(Dimension { cell_width, 10 * line_height });
  } else {
    set_preferred_size(Dimension { 10 * cell_width, line_height });
  }
}

}
