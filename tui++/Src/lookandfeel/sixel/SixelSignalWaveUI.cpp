#include <tui++/lookandfeel/sixel/SixelSignalWaveUI.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tui::laf {

std::optional<Dimension> SixelSignalWaveUI::get_preferred_size(
    std::shared_ptr<const Component> const &c) const {
  auto const &wave = static_cast<SignalWave const &>(*c);
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return std::nullopt;
  }
  auto const rows =
      std::max(1, LookAndFeel::get<int>(&wave, "SignalWave.Height", 3));
  return Dimension {
      10 * metrics->get_char_width('M'),
      rows * metrics->get_line_height(),
  };
}

void SixelSignalWaveUI::paint(
    Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &wave = static_cast<SignalWave const &>(*c);
  auto const width = wave.get_width();
  auto const height = wave.get_height();
  if (width <= 0 or height <= 0) {
    return;
  }

  if (auto background = wave.get_background_color()) {
    g.set_background_color(background);
    g.fill_rect(0, 0, width, height);
  }

  auto const color = this->get_wave_color(wave);
  if (not color) {
    return;
  }
  // fill_rect paints with the background color, so the wave color is the
  // background for the stroke.
  g.set_background_color(color);

  auto metrics = screen.get_text_metrics();
  auto const cell_width = std::max(1, metrics->get_char_width('M'));
  auto const line_height = std::max(1, metrics->get_line_height());
  auto const center = double(height) / 2.0;
  // One strip dot is half a text cell, as in the text delegate.
  auto const dot_width = double(cell_width) / 2.0;
  auto const speed = double(this->get_scroll_speed(wave));
  auto const dots = double(width) / dot_width;
  auto const travelled = speed * wave.get_phase_time();
  auto const offset = std::max(0.0, travelled - dots);
  auto const visible = std::min(dots, travelled);
  auto const wavelength = double(this->get_wave_length(wave)) * cell_width;
  auto const thickness = std::max(1, line_height / 16);

  for (auto x = 0; x < width; ++x) {
    auto const dot = double(x) / dot_width;
    if (dot >= visible) {
      break;
    }
    auto const phase_dot = offset + dot;
    auto const level = wave.get_level_at(phase_dot / speed);
    auto const amplitude =
        std::max(0.0, center - double(line_height) / 4.0) * level;
    auto const phase =
        2.0 * std::numbers::pi * phase_dot * dot_width / wavelength;
    auto const y = int(std::lround(center - amplitude * std::sin(phase)));
    auto const top = std::clamp(y, 0, std::max(0, height - thickness));
    g.fill_rect(x, top, 1, thickness);
  }
}

}
