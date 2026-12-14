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

// The trace's timebase: the UIs draw one dot per 1/speed seconds of the level
// history. The newest dot is at the right edge; until the strip fills the wave
// grows from the left, afterwards it scrolls left. A strip dot is a braille
// dot, so a text cell is two dots on every delegate.
struct WaveTrace {
  double speed = 1;
  double offset = 0;
  double visible = 0;

  static WaveTrace from(SignalWave const &wave, double speed, double dots) {
    auto const travelled = speed * wave.get_phase_time();
    return {
        speed,
        std::max(0.0, travelled - dots),
        std::min(dots, travelled),
    };
  }

  // The history's dot under the strip's dot `dot`, and the time it was drawn.
  double phase_dot(double dot) const { return this->offset + dot; }
  double time_at(double dot) const { return this->phase_dot(dot) / this->speed; }
};

// The five-row filled band: font-independent, used when the terminal font has
// no braille patterns.
void paint_cells(Graphics &g, SignalWave const &wave, Color const &color,
                 int wave_length, int scroll_speed) {
  auto const width = wave.get_width();
  auto const rows = std::max(1, wave.get_height());
  auto const center_row = rows / 2;
  auto const center = double(rows) / 2.0;
  auto const trace = WaveTrace::from(
      wave, double(std::max(1, scroll_speed)), 2.0 * double(width));
  auto const wavelength = double(std::max(1, wave_length) * 2);

  g.set_background_color(color);
  for (auto x = 0; x < width; ++x) {
    auto const dot = 2.0 * double(x) + 1.0;
    if (dot >= trace.visible) {
      break;
    }
    auto const phase =
        2.0 * std::numbers::pi * trace.phase_dot(dot) / wavelength;
    auto const level = wave.get_level_at(trace.time_at(dot));
    auto const amplitude = (double(rows) / 2.0 - 0.5) * level;
    auto const y = center - amplitude * std::sin(phase);
    auto const row = std::clamp(int(std::floor(y)), 0, rows - 1);
    auto const top = std::min(center_row, row);
    auto const bottom = std::max(center_row, row);
    g.fill_rect(x, top, 1, bottom - top + 1);
  }
}

// One text row of braille: each cell is a 2x4 dot grid, so a cell carries two
// horizontal samples and the grid has four dot rows. A four-row sine cannot
// resolve a linear amplitude — a centred one only ever uses two rows or all
// four — so each sample's level picks a dot-row span instead: a flat line, then
// one more row per step up to the whole grid. The dot numbering is the braille
// one: the left column is dots 1, 2, 3, 7 and the right column is dots 4, 5,
// 6, 8.
void paint_braille(Graphics &g, SignalWave const &wave, Color const &color,
                   int wave_length, int scroll_speed) {
  static constexpr std::uint8_t dot_bits[2][4] = {
      { 0x01, 0x02, 0x04, 0x40 },
      { 0x08, 0x10, 0x20, 0x80 },
  };
  static constexpr int span_rows[4][2] = {
      { 2, 2 },
      { 1, 2 },
      { 0, 2 },
      { 0, 3 },
  };

  auto const width = wave.get_width();
  if (width <= 0) {
    return;
  }
  auto const trace = WaveTrace::from(
      wave, double(std::max(1, scroll_speed)), 2.0 * double(width));
  if (trace.visible <= 0) {
    return;
  }
  auto const wavelength = double(std::max(1, wave_length) * 2);

  g.set_foreground_color(color);
  auto previous = -1;
  for (auto x = 0; x < width; ++x) {
    if (2.0 * double(x) >= trace.visible) {
      break;
    }
    auto mask = std::uint8_t { 0 };
    for (auto column = 0; column < 2; ++column) {
      auto const dot = 2.0 * double(x) + double(column);
      if (dot >= trace.visible) {
        continue;
      }
      auto const level = wave.get_level_at(trace.time_at(dot));
      // The meter is dB-normalized, so the square root lifts the quiet end and
      // normal speech already climbs past the flat line.
      auto const step = std::clamp(
          int(std::lround(3.0 * std::sqrt(level))), 0, 3);
      auto const low = span_rows[step][0];
      auto const high = span_rows[step][1];
      auto const phase =
          2.0 * std::numbers::pi * trace.phase_dot(dot) / wavelength;
      auto const row = low + int(std::lround(
          double(high - low) * (0.5 + 0.5 * std::sin(phase))));
      auto const *bits = dot_bits[column];
      if (previous < 0) {
        mask |= bits[row];
      } else {
        for (auto r = std::min(previous, row);
             r <= std::max(previous, row); ++r) {
          mask |= bits[r];
        }
      }
      previous = row;
    }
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
      1, LookAndFeel::get<int>(&wave, "SignalWave.ScrollSpeed", 4));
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
