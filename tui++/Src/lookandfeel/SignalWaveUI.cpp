#include <tui++/lookandfeel/SignalWaveUI.h>

#include <tui++/Char.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tui::laf {

void SignalWaveUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  // The strip clears its own face, so a moving wave never leaves a glyph
  // behind; the background is the track the wave is drawn on.
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "SignalWave.BackgroundColor",
                              "SignalWave.ForegroundColor");
}

std::optional<Dimension>
SignalWaveUI::get_preferred_size(
    std::shared_ptr<const Component> const &c) const {
  auto const &wave = static_cast<SignalWave const &>(*c);
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return std::nullopt;
  }
  auto const rows = std::max(
      1, LookAndFeel::get<int>(&wave, "SignalWave.Height", 3));
  return Dimension {
      10 * metrics->get_char_width('M'),
      rows * metrics->get_line_height(),
  };
}

std::optional<Color>
SignalWaveUI::get_wave_color(SignalWave const &wave) const {
  auto color = std::optional<Color> { };
  switch (wave.get_state()) {
    case SignalWave::State::LIVE:
      color = LookAndFeel::get<std::optional<Color>>(
          &wave, "SignalWave.ActiveColor");
      break;
    case SignalWave::State::MUTED:
      color = LookAndFeel::get<std::optional<Color>>(
          &wave, "SignalWave.MutedColor");
      break;
    case SignalWave::State::IDLE:
      color = LookAndFeel::get<std::optional<Color>>(
          &wave, "SignalWave.IdleColor");
      break;
  }
  return color ? color : wave.get_foreground_color();
}

int SignalWaveUI::get_wave_length(SignalWave const &wave) const {
  return std::max(
      1, LookAndFeel::get<int>(&wave, "SignalWave.WaveLength", 4));
}

int SignalWaveUI::get_scroll_speed(SignalWave const &wave) const {
  return std::max(
      0, LookAndFeel::get<int>(&wave, "SignalWave.ScrollSpeed", 6));
}

void SignalWaveUI::paint(Graphics &g,
                         std::shared_ptr<const Component> const &c) const {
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
  g.set_foreground_color(color);

  // The strip is `height` rows of eight sub-rows each; the wave's center line
  // is between the rows, and the amplitude leaves half a sub-row of margin at
  // each edge. The glyph fills from its cell's bottom to the sample, so the
  // tops of the glyphs trace the sine.
  auto const rows = std::max(1, height);
  auto const center = double(rows) * 4.0;
  auto const amplitude =
      std::max(0.0, double(rows) * 4.0 - 2.0) * wave.get_level();
  auto const wavelength = double(this->get_wave_length(wave));
  auto const speed = double(this->get_scroll_speed(wave));
  auto const now = wave.get_phase_time();

  for (auto x = 0; x < width; ++x) {
    auto const phase = 2.0 * std::numbers::pi *
                       ((double(x) - speed * now) / wavelength);
    auto const value = center - amplitude * std::sin(phase);
    auto const sub =
        std::clamp(value, 0.0, double(rows * 8) - 0.001);
    auto const row = std::clamp(int(sub / 8.0), 0, rows - 1);
    auto const fraction = sub - double(row) * 8.0;
    auto const fill = std::clamp(8 - int(std::floor(fraction)), 1, 8);
    g.draw_char(Char(char32_t(0x2581 + fill - 1)), x, row);
  }
}

}
