// Exercises the helpers the effects build on: the easing curves, the cell
// orders, the glyph ramps and CellGrid's cell addressing and text writing.
#include <tui++/effects/CellGrid.h>
#include <tui++/effects/Easing.h>
#include <tui++/effects/GlyphRamp.h>
#include <tui++/effects/Order.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace tui;
using namespace tui::effects;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

bool near(double value, double expected) {
  return std::abs(value - expected) < 1e-9;
}

}

void test_EffectHelpers() {
  std::fprintf(stderr, "test_EffectHelpers: easing, order, ramps and the cell grid\n");

  // Every curve starts at 0 and ends at 1.
  for (auto value = int(Easing::LINEAR); value <= int(Easing::BOUNCE_IN_OUT); ++value) {
    auto const easing = Easing(value);
    CHECK(near(ease(easing, 0.0), 0.0));
    CHECK(near(ease(easing, 1.0), 1.0));
  }
  CHECK(near(ease(Easing::LINEAR, 0.5), 0.5));
  CHECK(near(ease(Easing::QUAD_IN, 0.5), 0.25));
  CHECK(near(ease(Easing::CUBIC_OUT, 0.5), 0.875));
  CHECK(ease(Easing::BACK_OUT, 0.7) > 1.0);

  // Orders span 0..1 along their axis; a collapsed axis contributes 0.
  CHECK(near(order_rank(Order::LEFT_TO_RIGHT, 0, 1, 4, 2), 0.0));
  CHECK(near(order_rank(Order::LEFT_TO_RIGHT, 3, 0, 4, 2), 1.0));
  CHECK(near(order_rank(Order::RIGHT_TO_LEFT, 0, 0, 4, 2), 1.0));
  CHECK(near(order_rank(Order::RIGHT_TO_LEFT, 3, 0, 4, 2), 0.0));
  CHECK(near(order_rank(Order::TOP_TO_BOTTOM, 2, 1, 4, 2), 1.0));
  CHECK(near(order_rank(Order::BOTTOM_TO_TOP, 2, 0, 4, 2), 1.0));
  CHECK(near(order_rank(Order::LEFT_TO_RIGHT, 0, 1, 1, 3), 0.0));
  CHECK(near(order_rank(Order::CENTER_OUT, 1, 1, 3, 3), 0.0));
  CHECK(near(order_rank(Order::CENTER_OUT, 0, 0, 3, 3), 1.0));
  CHECK(near(order_rank(Order::CENTER_IN, 0, 0, 3, 3), 0.0));
  CHECK(near(order_rank(Order::CENTER_IN, 1, 1, 3, 3), 1.0));

  auto const random = order_rank(Order::RANDOM, 1, 2, 5, 4, 42);
  CHECK(near(random, order_rank(Order::RANDOM, 1, 2, 5, 4, 42)));
  CHECK(random >= 0.0 and random < 1.0);
  CHECK(random != order_rank(Order::RANDOM, 1, 2, 5, 4, 43));

  auto const noise = cell_noise(1, 2, 3, 4);
  CHECK(near(noise, cell_noise(1, 2, 3, 4)));
  CHECK(noise >= 0.0 and noise < 1.0);
  CHECK(noise != cell_noise(1, 2, 4, 4));

  // Glyph ramps step through their symbols and clamp at the ends.
  auto const shades = GlyphRamp::shades();
  CHECK(shades.size() == 4);
  CHECK(shades.at(0.0).get_code() == 0x2588);
  CHECK(shades.at(0.99).get_code() == 0x2591);
  CHECK(shades.at(1.0).get_code() == 0x2591);
  auto const blocks = GlyphRamp::blocks();
  CHECK(blocks.size() == 8);
  CHECK(blocks.at(1.0).get_code() == 0x2588);
  auto const ascii = GlyphRamp::ascii();
  CHECK(ascii.size() == 6);
  CHECK(ascii.at(0.0) == Char { '@' });
  CHECK(ascii.at(1.0) == Char { ' ' });
  CHECK(GlyphRamp { }.at(0.5) == Char { ' ' });
  CHECK(GlyphRamp { "ab" }.size() == 2);

  // CellGrid: addressing, out-of-range access, multi-line and wide-glyph
  // text.
  CellGrid grid { 5, 2 };
  CHECK(grid.get_columns() == 5 and grid.get_rows() == 2);
  CHECK(grid.at(0, 0).is_empty());
  grid.at(-1, 0).glyph = Char { 'X' };
  CHECK(grid.at(0, 0).is_empty());
  CHECK(grid.at(9, 9).is_empty());

  auto const red = Color { 200, 10, 20 };
  grid.set_text(0, 0, "A\xE6\xB1\x89\nB", red);
  CHECK(grid.at(0, 0).glyph == Char { 'A' });
  CHECK((grid.at(0, 0).foreground == red));
  CHECK(grid.at(1, 0).glyph.get_code() == 0x6C49);
  CHECK(grid.at(2, 0).is_empty());
  CHECK(grid.at(0, 1).glyph == Char { 'B' });
  CHECK(grid.at(1, 1).is_empty());
  grid.set_text(-1, 0, "x");
  CHECK(grid.at(0, 0).glyph == Char { 'A' });
}
