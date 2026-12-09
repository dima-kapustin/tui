#pragma once

// The standard terminal color tables: the 16 ANSI colors and the 256-color
// xterm palette (the 16 system colors, a 6x6x6 cube and 24 grays). The
// values are RGB, so both the color picker can show them and the text screen
// can map a program color back to them.

#include <tui++/Color.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace tui::palette {

// The ANSI/VGA system colors in xterm order: 0-7 normal, 8-15 bright.
inline constexpr std::array<Color, 16> ANSI16 = {
  BLACK_COLOR, RED_COLOR, GREEN_COLOR, YELLOW_COLOR,
  BLUE_COLOR, MAGENTA_COLOR, CYAN_COLOR, LIGHT_GRAY_COLOR,
  GRAY_COLOR, LIGHT_RED_COLOR, LIGHT_GREEN_COLOR, LIGHT_YELLOW_COLOR,
  LIGHT_BLUE_COLOR, LIGHT_MAGENTA_COLOR, LIGHT_CYAN_COLOR, WHITE_COLOR,
};

constexpr Color xterm256_at(std::size_t index) {
  if (index < ANSI16.size()) {
    return ANSI16[index];
  }
  if (index < 232) {
    auto step = index - 16;
    auto level = [](std::size_t step) {
      return uint8_t(step ? 55 + step * 40 : 0);
    };
    return Color { level(step / 36), level((step / 6) % 6), level(step % 6) };
  }
  auto level = uint8_t((index - 232) * 10 + 8);
  return Color { level, level, level };
}

inline constexpr std::array<Color, 256> XTERM256 = []<std::size_t ... Steps>(std::index_sequence<Steps...>) {
  return std::array<Color, 256> { xterm256_at(Steps)... };
}(std::make_index_sequence<256> { });

static_assert(ANSI16.size() == 16);
static_assert(XTERM256.size() == 256);
static_assert(XTERM256[1] == Color { 128, 0, 0 });
static_assert(XTERM256[15] == WHITE_COLOR);
static_assert(XTERM256[16] == Color { 0, 0, 0 });
static_assert(XTERM256[17] == Color { 0, 0, 95 });
static_assert(XTERM256[231] == Color { 255, 255, 255 });
static_assert(XTERM256[232] == Color { 8, 8, 8 });
static_assert(XTERM256[255] == Color { 238, 238, 238 });

}
