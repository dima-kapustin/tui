#include <tui++/terminal/sixel/SixelFont.h>

#include <cassert>
#include <cstdio>

using namespace tui;

namespace {

int ink_sum(GlyphMask const &mask) {
  auto sum = 0;
  for (auto value : mask.coverage) {
    sum += value;
  }
  return sum;
}

}

// The sixel text renderer: the embedded outline face covers printable ASCII
// with antialiased ink, the bitmap table keeps the widget symbols and the
// missing-glyph box, and the cache hands back the same mask for the same key.
void test_SixelFont() {
  auto font = SixelFont(8);
  assert(font.has_face());

  for (auto code = char32_t(' '); code <= '~'; ++code) {
    auto const &mask = font.get(code, 16, Font::PLAIN);
    if (code != ' ') {
      assert(mask.width > 0 and mask.height > 0 and ink_sum(mask) > 0);
    }
  }

  assert(&font.get('A', 16, Font::PLAIN) == &font.get('A', 16, Font::PLAIN));
  assert(&font.get('A', 16, Font::PLAIN) != &font.get('A', 16, Font::BOLD));

  // Eight shades must include coverage between "no ink" and "full ink".
  auto intermediate = false;
  for (auto value : font.get('A', 32, Font::PLAIN).coverage) {
    intermediate = intermediate or (value != 0 and value != 255);
  }
  assert(intermediate);

  auto const &plain = font.get('A', 16, Font::PLAIN);
  assert(ink_sum(font.get('A', 16, Font::BOLD)) > ink_sum(plain));
  assert(font.get('A', 16, Font::ITALIC).coverage != plain.coverage);

  // The levels are a hard cap: 0 draws a 1-bit glyph.
  auto hard = SixelFont(0);
  for (auto value : hard.get('A', 16, Font::PLAIN).coverage) {
    assert(value == 0 or value == 255);
  }

  // Stem darkening lifts partial coverage and leaves blank and full ink.
  auto darkened = SixelFont(8, 50);
  auto const &before = font.get('A', 16, Font::PLAIN);
  auto const &after = darkened.get('A', 16, Font::PLAIN);
  assert(before.coverage.size() == after.coverage.size());
  auto lifted = false;
  for (auto i = std::size_t { 0 }; i < before.coverage.size(); ++i) {
    auto original = before.coverage[i];
    auto darkened_value = after.coverage[i];
    assert(original != 0 or darkened_value == 0);
    assert(original != 255 or darkened_value == 255);
    assert(darkened_value >= original);
    lifted = lifted or darkened_value > original;
  }
  assert(lifted);

  // The widget indicator code point and an unknown one both rasterize from
  // the face; the unknown one through its .notdef box.
  auto const &box = font.get(0x2610, 16, Font::PLAIN);
  assert(box.width > 0 and box.height > 0 and ink_sum(box) > 0);
  auto const &missing = font.get(0x10FFFF, 16, Font::PLAIN);
  assert(missing.width > 0 and missing.height > 0 and ink_sum(missing) > 0);

  // The split pane's one-touch arrows exist in the face; the medium triangles
  // (U+23F4..F7) do not, and would draw the .notdef box instead. The small
  // arrows are the ones the menus use.
  for (auto code : { char32_t(0x25C2), char32_t(0x25B8), char32_t(0x25B4), char32_t(0x25BE) }) {
    assert(font.get(code, 16, Font::PLAIN).coverage != missing.coverage);
  }

  // On a screen whose framebuffer pixels are displayed taller than wide (a
  // terminal scaling its sixel cell to a different physical cell) the glyph
  // ink is compressed vertically by the unit aspect: the advance width is
  // unchanged and the taller glyph keeps its proportions when displayed.
  auto stretched = SixelFont(8, 0, 1.1);
  auto const &normal = font.get('M', 16, Font::PLAIN);
  auto const &compressed = stretched.get('M', 16, Font::PLAIN);
  assert(compressed.width == normal.width);
  assert(compressed.height < normal.height);
  assert(compressed.top + compressed.height <= 2 * 16);

  std::printf("PASS SixelFont\n");
}
