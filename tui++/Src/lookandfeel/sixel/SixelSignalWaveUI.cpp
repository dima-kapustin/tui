#include <tui++/lookandfeel/sixel/SixelSignalWaveUI.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>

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
  // One strip dot is half a text cell, as in the text delegate.
  auto const dot_width = double(cell_width) / 2.0;
  auto const speed = double(this->get_scroll_speed(wave));
  auto const dots = double(width) / dot_width;
  auto const travelled = speed * wave.get_phase_time();
  auto const offset = std::max(0.0, travelled - dots);
  auto const visible = std::min(dots, travelled);
  auto const rtl = wave.get_direction() == SignalWave::Direction::RIGHT_TO_LEFT;
  auto const start = rtl ? dots - visible : 0.0;
  auto const bar_width = std::max(1, int(std::lround(dot_width * 0.6)));
  auto const gap = (dot_width - double(bar_width)) / 2.0;

  for (auto index = 0; index < int(std::ceil(dots)); ++index) {
    auto const dot = double(index);
    if (dot < start or dot >= start + visible) {
      continue;
    }
    auto const level = wave.get_level_at((offset + dot - start) / speed);
    auto const bar_height = std::clamp(
        int(std::lround(level * double(height))), 1, height);
    auto const top = (height - bar_height) / 2;
    auto const left = int(std::lround(dot * dot_width + gap));
    g.fill_rect(left, top, bar_width, bar_height);
  }
}

}
