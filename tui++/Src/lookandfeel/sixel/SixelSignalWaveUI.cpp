#include <tui++/lookandfeel/sixel/SixelSignalWaveUI.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tui::laf {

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
  auto const amplitude =
      std::max(0.0, center - double(line_height) / 4.0) * wave.get_level();
  auto const wavelength = double(this->get_wave_length(wave)) * cell_width;
  auto const speed = double(this->get_scroll_speed(wave)) * cell_width;
  auto const now = wave.get_phase_time();
  auto const thickness = std::max(1, line_height / 16);

  for (auto x = 0; x < width; ++x) {
    auto const phase = 2.0 * std::numbers::pi *
                       ((double(x) - speed * now) / wavelength);
    auto const y = int(std::lround(center - amplitude * std::sin(phase)));
    auto const top = std::clamp(y, 0, std::max(0, height - thickness));
    g.fill_rect(x, top, 1, thickness);
  }
}

}
