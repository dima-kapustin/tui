// Exercises the text backend's image renderer: the glyph and its two colours
// chosen together for solid, half, checkerboard, inverse and colour cells,
// alpha, clipping and downscaling.
#include <tui++/Image.h>
#include <tui++/terminal/text/TextImageEncoder.h>

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <vector>

using namespace tui;

namespace {

template<typename Paint>
std::shared_ptr<Image> make_image(int width, int height, Paint paint) {
  auto pixels = std::vector<uint8_t>(std::size_t(width) * height * 4, 255);
  for (auto y = 0; y < height; ++y) {
    for (auto x = 0; x < width; ++x) {
      paint(x, y, pixels.data() + (std::size_t(y) * width + x) * 4);
    }
  }
  return Image::from_rgba(width, height, std::move(pixels));
}

void set_gray(uint8_t *pixel, int value) {
  pixel[0] = pixel[1] = pixel[2] = uint8_t(value);
  pixel[3] = 255;
}

// The ink mask of the top-left box corner the encoder's glyph table uses.
constexpr uint32_t corner_mask() {
  auto mask = uint32_t { 0 };
  for (auto y = 0; y < 8; ++y) {
    for (auto x = 0; x < 4; ++x) {
      if ((x >= 1 and x < 3 and y < 4) or (x >= 1 and x < 4 and y >= 3 and y < 5)) {
        mask |= uint32_t { 1 } << (y * 4 + x);
      }
    }
  }
  return mask;
}

}

void test_TextImageEncoder() {
  std::fprintf(stderr, "test_TextImageEncoder: joint glyph/colour fits, alpha, clipping and scaling\n");

  // A cell split into a white top half and a black bottom half: the darker
  // samples are the ink, so the lower half block is an exact match.
  {
    auto image = make_image(4, 8, [](int, int y, uint8_t *pixel) {
      set_gray(pixel, y < 4 ? 255 : 0);
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 });
    assert(cells.size() == 1);
    assert(cells[0].glyph == char32_t(0x2584)); // ▄
    assert((cells[0].foreground == Color { 0, 0, 0 }));
    assert((cells[0].background == Color { 255, 255, 255 }));
  }

  // A flat cell has no ink: a space paints its own background color.
  {
    auto image = make_image(4, 8, [](int, int, uint8_t *pixel) {
      set_gray(pixel, 255);
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 });
    assert(cells.size() == 1);
    assert(cells[0].glyph == char32_t(' '));
    assert((cells[0].foreground == Color { 255, 255, 255 }));
    assert((cells[0].background == Color { 255, 255, 255 }));
  }

  // A checkerboard is the medium shade exactly.
  {
    auto image = make_image(4, 8, [](int x, int y, uint8_t *pixel) {
      set_gray(pixel, (x + y) % 2 == 0 ? 0 : 255);
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 });
    assert(cells.size() == 1);
    assert(cells[0].glyph == char32_t(0x2592)); // ▒
  }

  // The full set restores the vertical eighths; the safe set does not emit
  // them, so a font without the range never sees a placeholder.
  {
    auto image = make_image(4, 8, [](int, int y, uint8_t *pixel) {
      set_gray(pixel, y < 7 ? 0 : 255);
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, std::nullopt, GlyphSet::FULL);
    assert(cells.size() == 1);
    assert(cells[0].glyph == char32_t(0x2581)); // ▁
    assert((cells[0].foreground == Color { 255, 255, 255 }));
    assert((cells[0].background == Color { 0, 0, 0 }));
  }

  // The inverse of the top-left corner (ink everywhere except the corner):
  // the nearest glyph is the corner drawn inversely, with the colors swapped.
  {
    auto const corner = corner_mask();
    auto image = make_image(4, 8, [corner](int x, int y, uint8_t *pixel) {
      auto const ink = (corner >> (y * 4 + x)) & 1;
      set_gray(pixel, ink ? 255 : 0);
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 });
    assert(cells.size() == 1);
    assert(cells[0].glyph == char32_t(0x250C)); // ┌
    assert((cells[0].foreground == Color { 255, 255, 255 }));
    assert((cells[0].background == Color { 0, 0, 0 }));
  }

  // A fully transparent cell is skipped with and without a background, so a
  // background image does not erase what is behind it.
  {
    auto image = make_image(4, 8, [](int, int, uint8_t *pixel) {
      pixel[0] = pixel[1] = pixel[2] = pixel[3] = 0;
    });
    assert(TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 }).empty());
    assert(TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, Color { 1, 2, 3 }).empty());
  }

  // A translucent sample composites against the background color.
  {
    auto image = make_image(4, 8, [](int, int, uint8_t *pixel) {
      pixel[0] = 255;
      pixel[1] = pixel[2] = 0;
      pixel[3] = 128;
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, Color { 0, 255, 0 });
    assert(cells.size() == 1);
    assert(cells[0].foreground.red() > 100);
    assert(cells[0].foreground.green() > 100);
  }

  // The glyph and its two colours are chosen together, so a cell split into
  // two colours keeps both on the sides the glyph paints them: the left and
  // right halves are red and blue, the two-colour fit is exact, and an
  // identical neighbour cell encodes the same way.
  {
    auto image = make_image(8, 8, [](int x, int, uint8_t *pixel) {
      auto const red = x % 4 < 2;
      pixel[0] = red ? 255 : 0;
      pixel[1] = 0;
      pixel[2] = red ? 0 : 255;
      pixel[3] = 255;
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 2, 1 }, { 0, 0, 2, 1 });
    assert(cells.size() == 2);
    for (auto const &cell : cells) {
      assert(cell.glyph == char32_t(0x258C)); // ▌
      assert((cell.foreground == Color { 255, 0, 0 }));
      assert((cell.background == Color { 0, 0, 255 }));
    }
  }

  // The clip keeps only the cells it covers, addressed in screen coordinates.
  {
    auto image = make_image(8, 16, [](int, int, uint8_t *pixel) {
      set_gray(pixel, 200);
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 2, 2 }, { 1, 0, 1, 2 });
    assert(cells.size() == 2);
    assert(cells[0].x == 1 and cells[0].y == 0);
    assert(cells[1].x == 1 and cells[1].y == 1);
  }

  // A large image downscaled into a few cells emits one cell per destination
  // cell and stays within the color range.
  {
    auto image = make_image(64, 64, [](int x, int, uint8_t *pixel) {
      set_gray(pixel, x * 4);
    });
    auto cells = TextImageEncoder::encode(*image, { 0, 0, 2, 2 }, { 0, 0, 2, 2 });
    assert(cells.size() == 4);
    for (auto const &cell : cells) {
      assert(cell.x >= 0 and cell.x < 2);
      assert(cell.y >= 0 and cell.y < 2);
    }
  }
}
