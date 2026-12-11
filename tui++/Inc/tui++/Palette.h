#pragma once

// The standard terminal color tables: the 16 system colors (as the common
// terminal schemes show them), the 88-color xterm palette and the 256-color
// xterm palette. The values are RGB, so both the color picker can show them
// and the text screen can map a program color back to them.
//
// SGR 30-37/90-97 name the 16 system colors by index; which RGB a terminal
// shows for an index is its own choice, so the schemes below are the common
// defaults (the chooser offers them as previews). The 88- and 256-color
// tables start with ANSI16 for the same reason.

#include <tui++/Color.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace tui::palette {

// A surface pair for bars, footers and dialogs: the background the chrome is
// painted on and the foreground drawn on top of it.
struct ChromePalette {
  Color background;
  Color foreground;

  constexpr bool operator==(ChromePalette const &) const = default;
};

// The chrome that reads on a dark reference surface.
inline constexpr ChromePalette DARK_CHROME = {
  Color { 42, 44, 52 },
  Color { 220, 223, 228 },
};

// The chrome that reads on a light reference surface.
inline constexpr ChromePalette LIGHT_CHROME = {
  Color { 0xE4, 0xE6, 0xEB },
  Color { 0x1F, 0x23, 0x28 },
};

// Picks the chrome pair for a reference surface (normally the content
// background the bar sits against): a dark reference takes the dark chrome,
// a light one the light chrome. Both directions preserve the reference's
// brightness, so the chrome reads as a layer of the same surface.
constexpr ChromePalette chrome_palette(Color const &reference) {
  return is_dark(reference) ? DARK_CHROME : LIGHT_CHROME;
}

// The ANSI/VGA system colors in xterm order: 0-7 normal, 8-15 bright. This is
// the tree's default scheme (the color chooser's first palette).
inline constexpr std::array<Color, 16> ANSI16 = {
  BLACK_COLOR, RED_COLOR, GREEN_COLOR, YELLOW_COLOR,
  BLUE_COLOR, MAGENTA_COLOR, CYAN_COLOR, LIGHT_GRAY_COLOR,
  GRAY_COLOR, LIGHT_RED_COLOR, LIGHT_GREEN_COLOR, LIGHT_YELLOW_COLOR,
  LIGHT_BLUE_COLOR, LIGHT_MAGENTA_COLOR, LIGHT_CYAN_COLOR, WHITE_COLOR,
};

// The 16 system colors as xterm shows them by default.
inline constexpr std::array<Color, 16> ANSI16_XTERM = {
  Color { 0, 0, 0 }, Color { 205, 0, 0 }, Color { 0, 205, 0 }, Color { 205, 205, 0 },
  Color { 0, 0, 238 }, Color { 205, 0, 205 }, Color { 0, 205, 205 }, Color { 229, 229, 229 },
  Color { 127, 127, 127 }, Color { 255, 0, 0 }, Color { 0, 255, 0 }, Color { 255, 255, 0 },
  Color { 92, 92, 255 }, Color { 255, 0, 255 }, Color { 0, 255, 255 }, Color { 255, 255, 255 },
};

// The 16 system colors of Windows Terminal's default (Campbell) scheme.
inline constexpr std::array<Color, 16> ANSI16_CAMPBELL = {
  Color { 12, 12, 12 }, Color { 197, 15, 31 }, Color { 19, 161, 14 }, Color { 193, 156, 0 },
  Color { 0, 55, 218 }, Color { 136, 23, 152 }, Color { 58, 150, 221 }, Color { 204, 204, 204 },
  Color { 118, 118, 118 }, Color { 231, 72, 86 }, Color { 22, 198, 12 }, Color { 249, 241, 165 },
  Color { 59, 120, 255 }, Color { 180, 0, 158 }, Color { 97, 214, 214 }, Color { 242, 242, 242 },
};

// The 16 system colors of the Linux console.
inline constexpr std::array<Color, 16> ANSI16_LINUX = {
  Color { 0, 0, 0 }, Color { 170, 0, 0 }, Color { 0, 170, 0 }, Color { 170, 85, 0 },
  Color { 0, 0, 170 }, Color { 170, 0, 170 }, Color { 0, 170, 170 }, Color { 170, 170, 170 },
  Color { 85, 85, 85 }, Color { 255, 85, 85 }, Color { 85, 255, 85 }, Color { 255, 255, 85 },
  Color { 85, 85, 255 }, Color { 255, 85, 255 }, Color { 85, 255, 255 }, Color { 255, 255, 255 },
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

// The xterm-88color palette: the 16 system colors, a 4x4x4 cube at the
// levels 0/139/205/255 and eight grays.
constexpr Color xterm88_at(std::size_t index) {
  if (index < ANSI16.size()) {
    return ANSI16[index];
  }
  if (index < 80) {
    constexpr std::array<uint8_t, 4> LEVELS = { 0, 139, 205, 255 };
    auto step = index - 16;
    return Color { LEVELS[step / 16], LEVELS[(step / 4) % 4], LEVELS[step % 4] };
  }
  constexpr std::array<uint8_t, 8> GRAYS = { 46, 92, 115, 139, 162, 185, 208, 231 };
  auto level = GRAYS[index - 80];
  return Color { level, level, level };
}

inline constexpr std::array<Color, 88> XTERM88 = []<std::size_t ... Steps>(std::index_sequence<Steps...>) {
  return std::array<Color, 88> { xterm88_at(Steps)... };
}(std::make_index_sequence<88> { });

static_assert(XTERM88.size() == 88);
static_assert(XTERM88[16] == Color { 0, 0, 0 });
static_assert(XTERM88[17] == Color { 0, 0, 139 });
static_assert(XTERM88[20] == Color { 0, 139, 0 });
static_assert(XTERM88[22] == Color { 0, 139, 205 });
static_assert(XTERM88[79] == Color { 255, 255, 255 });
static_assert(XTERM88[80] == Color { 46, 46, 46 });
static_assert(XTERM88[87] == Color { 231, 231, 231 });

}
