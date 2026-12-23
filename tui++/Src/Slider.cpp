#include <tui++/Slider.h>

#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SliderUI.h>

#include <algorithm>
#include <cstdint>

namespace tui {

Slider::Slider(int minimum, int maximum) {
  this->model->set_range_properties(minimum, 0, minimum, maximum);
}

void Slider::init() {
  base::init();
  update_preferred_size();
  set_focusable(true);
  // The window dispatcher retargets a drag to the press target only when the
  // window enables MOUSE_DRAG; the drag itself reaches the look-and-feel's
  // screen observer.
  enable_events(EventType::MOUSE_DRAG);
}

void Slider::add_notify() {
  if (auto ui = get_ui()) {
    ui->attach_to_window();
  }
  base::add_notify();
}

void Slider::remove_notify() {
  if (auto ui = get_ui()) {
    ui->detach_from_window();
  }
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
  // Round like SliderUI::set_value_from_pointer: with a floor here and a round
  // there a one-cell pointer step can move the thumb two cells, because the
  // two round trips disagree on the boundary cells.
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

}
