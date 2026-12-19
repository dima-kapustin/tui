#include <tui++/ProgressBar.h>

#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/ProgressBarUI.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace tui {

ProgressBar::ProgressBar(Orientation orientation, int minimum, int maximum) :
    axis(orientation) {
  this->model->set_range_properties(minimum, 0, minimum, maximum);

  // Every visible part of the bar derives from the model; the default model
  // drops a write that changes nothing, so a producer stepping the same value
  // does not repaint.
  this->model->add_listener([this](ChangeEvent &) {
    repaint();
  });
}

void ProgressBar::init() {
  base::init();
  update_preferred_size();
  set_focusable(false);
}

std::shared_ptr<laf::ComponentUI> ProgressBar::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

std::shared_ptr<laf::ProgressBarUI> ProgressBar::get_ui() const {
  return std::static_pointer_cast<laf::ProgressBarUI>(this->ui.value());
}

double ProgressBar::get_percent_complete() const {
  auto const minimum = this->model->get_minimum();
  auto const maximum = this->model->get_maximum_value();
  // The model keeps the value in [minimum, maximum - extent]; a zero range has
  // nothing left to complete.
  return maximum > minimum ? double(this->model->get_value() - minimum) / double(maximum - minimum) : 1.0;
}

void ProgressBar::set_orientation(Orientation new_orientation) {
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

void ProgressBar::set_string_painted(bool painted) {
  if (this->string_painted == painted) {
    return;
  }
  this->string_painted = painted;
  repaint();
}

void ProgressBar::set_string(std::string_view text) {
  // The bar paints one row; a line break becomes a space.
  auto value = std::string(text);
  for (auto &ch : value) {
    if (ch == '\r' or ch == '\n') {
      ch = ' ';
    }
  }
  if (this->text == value) {
    return;
  }
  this->text = std::move(value);
  repaint();
}

std::string ProgressBar::get_string() const {
  if (not this->text.empty()) {
    return this->text;
  }
  return std::to_string(int(std::lround(this->get_percent_complete() * 100.0))) + "%";
}

void ProgressBar::set_indeterminate(bool indeterminate) {
  if (this->indeterminate == indeterminate) {
    return;
  }
  this->indeterminate = indeterminate;
  if (indeterminate) {
    this->animation_index = 0;
    this->timer.set_period(this->animation_interval);
    this->timer.start();
  } else {
    this->timer.stop();
  }
  repaint();
}

void ProgressBar::set_animation_interval(std::chrono::milliseconds interval) {
  this->animation_interval = std::max(std::chrono::milliseconds::zero(), interval);
  this->timer.set_period(this->animation_interval);
  if (this->indeterminate) {
    // Apply the new period now instead of after the old one has elapsed.
    this->timer.start();
  }
}

void ProgressBar::tick() {
  if (not this->indeterminate) {
    return;
  }
  this->animation_index = (this->animation_index + 1) % ANIMATION_STEPS;
  repaint();
}

void ProgressBar::update_preferred_size() {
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
