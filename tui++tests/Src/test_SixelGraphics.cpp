// Exercises the sixel Graphics primitives against an off-screen SixelScreen:
// the anti-aliased coverage of strokes, ellipses, filled shapes, polygons,
// clipping and translation, and the degenerate cases that must stay empty.
#include <tui++/Color.h>
#include <tui++/Point.h>
#include <tui++/Stroke.h>
#include <tui++/terminal/sixel/SixelGraphics.h>
#include <tui++/terminal/sixel/SixelScreen.h>

#include <array>
#include <cstdio>
#include <cstdlib>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

Color pixel_at(SixelScreen const &screen, int x, int y) {
  auto const *pixels = screen.debug_pixels();
  auto const index = (std::size_t(y) * std::size_t(screen.get_pixel_width()) + std::size_t(x)) * 3;
  return Color { pixels[index], pixels[index + 1], pixels[index + 2] };
}

void clear(SixelScreen &screen, SixelGraphics &g) {
  g.set_stroke(Stroke::LIGHT);
  g.set_foreground_color(BLACK_COLOR);
  g.set_background_color(BLACK_COLOR);
  g.fill_rect(0, 0, screen.get_pixel_width(), screen.get_pixel_height());
}

void set_pen(Graphics &g, Color const &color) {
  g.set_foreground_color(color);
  g.set_background_color(color);
  g.set_stroke(Stroke::LIGHT);
}

void check_line(SixelScreen &screen, SixelGraphics &g) {
  auto const red = Color { 255, 0, 0 };
  clear(screen, g);
  set_pen(g, red);
  auto const horizontal = std::array<PointF, 2> { PointF { 4, 5 }, PointF { 20, 5 } };
  g.draw_polyline(horizontal, false);
  CHECK((pixel_at(screen, 10, 5) == red));
  CHECK((pixel_at(screen, 4, 5) == red));
  CHECK((pixel_at(screen, 20, 5) == red));
  CHECK((pixel_at(screen, 10, 4) == BLACK_COLOR));
  CHECK((pixel_at(screen, 10, 6) == BLACK_COLOR));
  CHECK((pixel_at(screen, 3, 5) == BLACK_COLOR));
  CHECK((pixel_at(screen, 21, 5) == BLACK_COLOR));

  // A diagonal stroke is anti-aliased: the pixels on the line are solid and
  // the neighbouring pixels carry partial coverage.
  clear(screen, g);
  set_pen(g, red);
  auto const diagonal = std::array<PointF, 2> { PointF { 10, 10 }, PointF { 20, 20 } };
  g.draw_polyline(diagonal, false);
  CHECK((pixel_at(screen, 15, 15) == red));
  auto const edge = pixel_at(screen, 15, 16);
  CHECK(edge.red() > 20 and edge.red() < 240);
  CHECK(edge.green() == 0 and edge.blue() == 0);

  // A heavy stroke covers its centre fully and its flanks partially, with the
  // total ink matching the requested two-pixel width.
  clear(screen, g);
  set_pen(g, red);
  g.set_stroke(Stroke::HEAVY);
  auto const heavy = std::array<PointF, 2> { PointF { 10, 30 }, PointF { 20, 30 } };
  g.draw_polyline(heavy, false);
  CHECK((pixel_at(screen, 15, 30) == red));
  CHECK(pixel_at(screen, 15, 29).red() > 20);
  CHECK(pixel_at(screen, 15, 31).red() > 20);
  CHECK((pixel_at(screen, 15, 28) == BLACK_COLOR));
  CHECK((pixel_at(screen, 15, 32) == BLACK_COLOR));
}

void check_ellipse(SixelScreen &screen, SixelGraphics &g) {
  auto const blue = Color { 0, 0, 255 };
  clear(screen, g);
  set_pen(g, blue);
  g.draw_ellipse({ 32, 32 }, 15, 15);
  CHECK((pixel_at(screen, 17, 32) == blue));
  CHECK((pixel_at(screen, 47, 32) == blue));
  CHECK((pixel_at(screen, 32, 17) == blue));
  CHECK((pixel_at(screen, 32, 47) == blue));
  CHECK((pixel_at(screen, 32, 32) == BLACK_COLOR));
  CHECK((pixel_at(screen, 16, 32) == BLACK_COLOR));
  CHECK((pixel_at(screen, 48, 32) == BLACK_COLOR));
  auto const diagonal = pixel_at(screen, 43, 43);
  CHECK(diagonal.blue() > 20 and diagonal.blue() < 240);
  CHECK(diagonal.red() == 0 and diagonal.green() == 0);

  clear(screen, g);
  set_pen(g, blue);
  g.draw_ellipse({ 32, 32 }, 0, 15);
  CHECK((pixel_at(screen, 32, 32) == BLACK_COLOR));

  auto const green = Color { 0, 255, 0 };
  clear(screen, g);
  set_pen(g, green);
  g.fill_ellipse({ 32, 32 }, 12, 12);
  CHECK((pixel_at(screen, 32, 32) == green));
  CHECK((pixel_at(screen, 27, 32) == green));
  CHECK((pixel_at(screen, 15, 32) == BLACK_COLOR));
  auto const rim = pixel_at(screen, 20, 32);
  CHECK(rim.green() > 50 and rim.green() < 220);
  CHECK(rim.red() == 0 and rim.blue() == 0);

  clear(screen, g);
  set_pen(g, green);
  g.fill_ellipse({ 32, 32 }, 12, 0);
  CHECK((pixel_at(screen, 32, 32) == BLACK_COLOR));
}

void check_fills(SixelScreen &screen, SixelGraphics &g) {
  auto const red = Color { 255, 0, 0 };
  clear(screen, g);
  set_pen(g, red);
  g.fill_triangle({ 4, 4 }, { 28, 4 }, { 4, 28 });
  CHECK((pixel_at(screen, 8, 8) == red));
  CHECK((pixel_at(screen, 26, 26) == BLACK_COLOR));
  auto const corner = pixel_at(screen, 4, 4);
  CHECK(corner.red() > 20 and corner.red() < 240);
  clear(screen, g);
  set_pen(g, red);
  g.fill_triangle({ 10, 10 }, { 20, 10 }, { 15, 10 });
  CHECK((pixel_at(screen, 15, 10) == BLACK_COLOR));

  // Even-odd fill: a square with an inner square cut out.
  auto const yellow = Color { 255, 255, 0 };
  clear(screen, g);
  set_pen(g, yellow);
  auto const polygon = std::array<PointF, 11> {
      PointF { 4, 4 }, PointF { 28, 4 }, PointF { 28, 28 }, PointF { 4, 28 }, PointF { 4, 12 }, PointF { 12, 12 },
      PointF { 12, 20 }, PointF { 20, 20 }, PointF { 20, 12 }, PointF { 12, 12 }, PointF { 4, 12 } };
  g.fill_polygon(polygon);
  CHECK((pixel_at(screen, 8, 8) == yellow));
  CHECK((pixel_at(screen, 6, 16) == yellow));
  CHECK((pixel_at(screen, 16, 16) == BLACK_COLOR));
  CHECK((pixel_at(screen, 30, 30) == BLACK_COLOR));

  clear(screen, g);
  set_pen(g, yellow);
  auto const too_few = std::array<PointF, 2> { PointF { 10, 10 }, PointF { 20, 20 } };
  g.fill_polygon(too_few);
  CHECK((pixel_at(screen, 15, 15) == BLACK_COLOR));
}

void check_rounded_rect(SixelScreen &screen, SixelGraphics &g) {
  auto const green = Color { 0, 255, 0 };
  clear(screen, g);
  set_pen(g, green);
  g.fill_rounded_rect(10, 10, 20, 20);
  CHECK((pixel_at(screen, 20, 20) == green));
  CHECK((pixel_at(screen, 20, 10) == green));
  CHECK((pixel_at(screen, 10, 10) == BLACK_COLOR));
  auto const fill_corner = pixel_at(screen, 12, 12);
  CHECK(fill_corner.green() > 50 and fill_corner.green() < 250);
  CHECK(fill_corner.red() == 0 and fill_corner.blue() == 0);

  auto const red = Color { 255, 0, 0 };
  clear(screen, g);
  set_pen(g, red);
  g.draw_rounded_rect(32, 10, 20, 20);
  CHECK((pixel_at(screen, 42, 10) == red));
  CHECK((pixel_at(screen, 42, 9) == BLACK_COLOR));
  CHECK((pixel_at(screen, 42, 20) == BLACK_COLOR));
  auto const stroke_corner = pixel_at(screen, 33, 13);
  CHECK(stroke_corner.red() > 20 and stroke_corner.red() < 240);
  CHECK(stroke_corner.green() == 0 and stroke_corner.blue() == 0);
}

void check_clip_and_translate(SixelScreen &screen, SixelGraphics &g) {
  auto const green = Color { 0, 255, 0 };
  clear(screen, g);
  auto sub = g.create(10, 20, 20, 20);
  sub->set_foreground_color(green);
  sub->set_background_color(green);
  auto const line = std::array<PointF, 2> { PointF { 0, 0 }, PointF { 30, 0 } };
  sub->draw_polyline(line, false);
  CHECK((pixel_at(screen, 10, 20) == green));
  CHECK((pixel_at(screen, 29, 20) == green));
  CHECK((pixel_at(screen, 9, 20) == BLACK_COLOR));
  CHECK((pixel_at(screen, 30, 20) == BLACK_COLOR));
}

}

void test_SixelGraphics() {
  std::fprintf(stderr, "test_SixelGraphics: primitives, coverage and clipping\n");
  auto screen = SixelScreen { { 16, 32 }, { 64, 64 } };
  auto g = SixelGraphics { screen };
  g.set_font(Font { "Monospaced", 16, Font::PLAIN });
  check_line(screen, g);
  check_ellipse(screen, g);
  check_fills(screen, g);
  check_rounded_rect(screen, g);
  check_clip_and_translate(screen, g);

  // The off-screen screen keeps the unit aspect it was built with, which the
  // fonts and shape painters read to compensate a terminal that stretches its
  // sixel cell.
  auto stretched = SixelScreen { { 16, 32 }, { 64, 64 }, 1.03125 };
  CHECK(stretched.get_unit_aspect_ratio() == 1.03125);
  std::fprintf(stderr, "test_SixelGraphics: ok\n");
}
