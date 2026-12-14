#include <tui++/lookandfeel/SignalWaveUI.h>

#include <tui++/Char.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

namespace tui::laf {

namespace {

std::string wave_style(SignalWave const &wave) {
  return LookAndFeel::get<std::string>(&wave, "SignalWave.Style",
                                       std::string("BRAILLE"));
}

// The five-row filled band: font-independent, used when the terminal font has
// no braille patterns.
void paint_cells(Graphics &g, SignalWave const &wave, Color const &color,
                 int wave_length, int scroll_speed) {
  auto const width = wave.get_width();
  auto const rows = std::max(1, wave.get_height());
  auto const center_row = rows / 2;
  auto const center = double(rows) / 2.0;
  auto const amplitude = (double(rows) / 2.0 - 0.5) * wave.get_level();
  auto const wavelength = double(std::max(1, wave_length));
  auto const speed = double(std::max(0, scroll_speed));
  auto const now = wave.get_phase_time();

  g.set_background_color(color);
  for (auto x = 0; x < width; ++x) {
    auto const phase = 2.0 * std::numbers::pi *
                       ((double(x) - speed * now) / wavelength);
    auto const y = center - amplitude * std::sin(phase);
    auto const row = std::clamp(int(std::floor(y)), 0, rows - 1);
    auto const top = std::min(center_row, row);
    auto const bottom = std::max(center_row, row);
    g.fill_rect(x, top, 1, bottom - top + 1);
  }
}

// One text row of braille: each cell is a 2x4 dot grid, so a cell carries two
// horizontal samples. A vertical run joins the previous sample to this one,
// which keeps the curve connected at four dot heights. The dot numbering is
// the braille one: the left column is dots 1, 2, 3, 7 and the right column is
// dots 4, 5, 6, 8.
void paint_braille(Graphics &g, SignalWave const &wave, Color const &color,
                   int wave_length, int scroll_speed) {
  static constexpr std::uint8_t dot_bits[2][4] = {
      { 0x01, 0x02, 0x04, 0x40 },
      { 0x08, 0x10, 0x20, 0x80 },
  };

  auto const width = wave.get_width();
  if (width <= 0) {
    return;
  }
  auto const amplitude = 1.5 * wave.get_level();
  auto const wavelength = double(std::max(1, wave_length) * 2);
  auto const speed = double(std::max(0, scroll_speed) * 2);
  auto const now = wave.get_phase_time();

  g.set_foreground_color(color);
  auto previous = -1;
  for (auto x = 0; x < width; ++x) {
    auto const left_phase = 2.0 * std::numbers::pi *
                            ((2.0 * double(x) - speed * now) / wavelength);
    auto const right_phase = 2.0 * std::numbers::pi *
                             ((2.0 * double(x) + 1 - speed * now) /
                              wavelength);
    auto const left = std::clamp(
        int(std::lround(1.5 - amplitude * std::sin(left_phase))), 0, 3);
    auto const right = std::clamp(
        int(std::lround(1.5 - amplitude * std::sin(right_phase))), 0, 3);

    auto mask = std::uint8_t { 0 };
    if (previous < 0) {
      mask |= dot_bits[0][left];
    } else {
      for (auto row = std::min(previous, left);
           row <= std::max(previous, left); ++row) {
        mask |= dot_bits[0][row];
      }
    }
    for (auto row = std::min(left, right); row <= std::max(left, right);
         ++row) {
      mask |= dot_bits[1][row];
    }
    previous = right;

    if (mask != 0) {
      g.draw_char(Char(char32_t(0x2800 + mask)), x, 0);
    }
  }
}

}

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
  // Braille is always one text row; the filled-band fallback keeps the
  // theme's row count.
  auto const rows =
      wave_style(wave) == "CELLS"
          ? std::max(1, LookAndFeel::get<int>(&wave, "SignalWave.Height", 5))
          : 1;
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
      1, LookAndFeel::get<int>(&wave, "SignalWave.WaveLength", 8));
}

int SignalWaveUI::get_scroll_speed(SignalWave const &wave) const {
  return std::max(
      0, LookAndFeel::get<int>(&wave, "SignalWave.ScrollSpeed", 12));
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

  auto const length = this->get_wave_length(wave);
  auto const speed = this->get_scroll_speed(wave);
  if (wave_style(wave) == "CELLS") {
    paint_cells(g, wave, *color, length, speed);
  } else {
    paint_braille(g, wave, *color, length, speed);
  }
}

}
