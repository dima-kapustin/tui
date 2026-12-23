#include <tui++/lookandfeel/ProgressBarUI.h>

#include <tui++/Graphics.h>
#include <tui++/ProgressBar.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace tui::laf {

namespace {

// The block the bar paints along its axis, in the backend's units, measured
// from the start of the track: the left for a horizontal bar, the bottom for a
// vertical one.
struct Span {
  int offset = 0;
  int length = 0;
};

// Paints the string centered over the bar.
//
//   - The track pass paints the whole string in the text color over the
//     track.
//   - The fill pass repaints the part over the fill in the filled text color,
//     clipped to the filled extent. It clips to the filled extent rather than
//     the track past it, because a glyph that ends exactly at a clip edge is
//     still drawn there.
void paint_string(Graphics &g, ProgressBar const &bar, int filled,
                  std::optional<Color> const &track,
                  std::optional<Color> const &fill) {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto const width = bar.get_width();
  auto const height = bar.get_height();
  auto const text = metrics->elide(bar.get_string(), width);
  if (text.empty()) {
    return;
  }
  auto const x = (width - metrics->get_width(text)) / 2;
  auto const y = (height - metrics->get_line_height()) / 2;
  auto const saved_clip = g.get_clip_rect();

  auto paint_pass = [&](std::optional<Color> const &background, std::optional<Color> const &foreground, int clip_width) {
    if (not background or not foreground or clip_width <= 0) {
      return;
    }
    g.set_clip_rect(saved_clip);
    g.clip_rect(0, 0, clip_width, height);
    g.set_background_color(background);
    g.set_foreground_color(foreground);
    g.draw_string(text, x, y);
  };

  paint_pass(track, LookAndFeel::get<std::optional<Color>>(&bar, "ProgressBar.TextColor"), width);
  paint_pass(fill, LookAndFeel::get<std::optional<Color>>(&bar, "ProgressBar.FilledTextColor"), filled);
  g.set_clip_rect(saved_clip);
}

}

void ProgressBarUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  this->bar = static_cast<ProgressBar *>(c.get());
  c->set_opaque(true);
  // The track is the component's background and the fill its foreground, the
  // two colors a Component already carries.
  LookAndFeel::install_colors(c.get(), "ProgressBar.TrackColor", "ProgressBar.FillColor");
  this->model_listener = forward_to_ui<ProgressBarUI>(std::weak_ptr<Component> { c }, &ProgressBarUI::model_changed);
  this->bar->model->add_listener(this->model_listener);
}

void ProgressBarUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  if (this->bar) {
    this->bar->model->remove_listener(this->model_listener);
  }
  this->bar = nullptr;
  this->model_listener = { };
  ComponentUI::uninstall_ui(c);
}

void ProgressBarUI::model_changed(ChangeEvent &) {
  if (this->bar) {
    this->bar->repaint();
  }
}

void ProgressBarUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &bar = static_cast<ProgressBar const &>(*c);
  auto const width = bar.get_width();
  auto const height = bar.get_height();
  if (width <= 0 or height <= 0) {
    return;
  }

  auto const horizontal = bar.get_orientation() == Orientation::HORIZONTAL;
  auto const extent = horizontal ? width : height;

  auto const track = c->get_background_color();
  if (track) {
    g.set_background_color(track);
    g.fill_rect(0, 0, width, height);
  }

  auto span = Span { };
  if (bar.is_indeterminate()) {
    // The block bounces between the two ends: the first half of the cycle
    // moves it along the track, the second half back.
    auto const block = std::max(1, extent / 4);
    auto const travel = extent - block;
    auto const half = ProgressBar::ANIMATION_STEPS / 2;
    auto const phase = bar.animation_index < half
                           ? double(bar.animation_index) / double(half)
                           : double(ProgressBar::ANIMATION_STEPS - bar.animation_index) / double(half);
    span = { int(std::lround(phase * double(travel))), block };
  } else {
    span.length = int(std::lround(bar.get_percent_complete() * double(extent)));
  }

  auto const fill = c->get_foreground_color();
  if (fill and span.length > 0) {
    g.set_background_color(fill);
    if (horizontal) {
      g.fill_rect(span.offset, 0, span.length, height);
    } else {
      // A vertical bar fills from the bottom up.
      g.fill_rect(0, height - span.offset - span.length, width, span.length);
    }
  }

  if (bar.is_string_painted() and horizontal and not bar.is_indeterminate()) {
    paint_string(g, bar, span.length, track, fill);
  }
}

}
