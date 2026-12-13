// Exercises the Image resource and the sizes TextMetrics reports for it: the
// RGBA wrapper's validation, the stb-backed decoding of an in-memory PNG, the
// text backend's placeholder box and the pixel backend's aspect fit.
#include <tui++/Image.h>
#include <tui++/TextMetrics.h>
#include <tui++/terminal/sixel/SixelTextMetrics.h>


#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

// The standard 67-byte 1x1 RGBA PNG: a fully transparent black pixel.
constexpr uint8_t TINY_PNG[] = {
  0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
  0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
  0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00, 0x00, 0x00,
  0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00,
  0x05, 0x00, 0x01, 0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49,
  0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
};

}

void test_Image() {
  std::fprintf(stderr, "test_Image: RGBA resources, PNG decoding and image measurement\n");

  // from_rgba keeps the dimensions and the row-major pixels, and reports an
  // alpha byte below 255.
  auto rgba = std::vector<uint8_t> {
    255, 0, 0, 255,
    0, 255, 0, 128,
  };
  auto image = Image::from_rgba(2, 1, rgba);
  CHECK(image);
  CHECK(image->get_width() == 2);
  CHECK(image->get_height() == 1);
  CHECK(image->get_pixels() == rgba);
  CHECK(image->has_alpha());

  // Every pixel fully opaque: no alpha.
  auto opaque = Image::from_rgba(1, 1, std::vector<uint8_t> { 10, 20, 30, 255 });
  CHECK(opaque);
  CHECK(not opaque->has_alpha());

  // A byte count that does not match the dimensions, or a non-positive
  // dimension, is rejected instead of producing a truncated image.
  CHECK(not Image::from_rgba(2, 1, std::vector<uint8_t> { 255, 0, 0, 255 }));
  CHECK(not Image::from_rgba(0, 1, std::vector<uint8_t> { }));
  CHECK(not Image::from_rgba(1, -1, std::vector<uint8_t> { }));

  // from_bytes decodes the PNG through stb: 1x1 of transparent black.
  auto decoded = Image::from_bytes(std::string_view { reinterpret_cast<char const *>(TINY_PNG), sizeof TINY_PNG });
  CHECK(decoded);
  CHECK(decoded->get_width() == 1);
  CHECK(decoded->get_height() == 1);
  CHECK((decoded->get_pixels() == std::vector<uint8_t> { 0, 0, 0, 0 }));
  CHECK(decoded->has_alpha());

  // Empty and undecodable bytes fail rather than return a broken image.
  CHECK(not Image::from_bytes(std::string_view { }));
  CHECK(not Image::from_bytes("not an image"));

  // load() reads the file in one bulk read and decodes it like from_bytes.
  {
    auto const path = std::string { "test_image_load.png" };
    {
      auto out = std::ofstream { path, std::ios::binary };
      out.write(reinterpret_cast<char const *>(TINY_PNG), sizeof TINY_PNG);
    }
    auto loaded = Image::load(path);
    CHECK(loaded);
    CHECK(loaded->get_width() == 1);
    CHECK(loaded->get_height() == 1);
    CHECK((loaded->get_pixels() == std::vector<uint8_t> { 0, 0, 0, 0 }));
    std::remove(path.c_str());
  }
  CHECK(not Image::load("test_image_missing.png"));

  // An empty file and a file too short for an image header fail rather than
  // read a partial image.
  {
    auto const path = std::string { "test_image_empty.png" };
    {
      auto out = std::ofstream { path, std::ios::binary };
    }
    CHECK(not Image::load(path));
    std::remove(path.c_str());
  }
  {
    auto const path = std::string { "test_image_truncated.png" };
    {
      auto out = std::ofstream { path, std::ios::binary };
      out.write(reinterpret_cast<char const *>(TINY_PNG), sizeof TINY_PNG / 8);
    }
    CHECK(not Image::load(path));
    std::remove(path.c_str());
  }

  // The text backend reserves a deterministic placeholder: 40 cells wide and
  // three lines tall, capped by the bounds it is given.
  auto cell_metrics = TextMetrics { Font { } };
  CHECK((cell_metrics.get_image_size(*image, 0) == Dimension { 40, 3 }));
  CHECK((cell_metrics.get_image_size(*image, 10) == Dimension { 10, 3 }));
  CHECK((cell_metrics.get_image_size(*image, 0, 2) == Dimension { 40, 2 }));
  CHECK((cell_metrics.get_image_size(*image, 10, 1) == Dimension { 10, 1 }));

  // The pixel backend aspect-fits the image's own pixels into the bounds.
  auto pixel_metrics = SixelTextMetrics { Font { "Monospaced", 16 } };
  auto wide = Image::from_rgba(100, 50, std::vector<uint8_t>(100 * 50 * 4, 255));
  CHECK(wide);
  CHECK((pixel_metrics.get_image_size(*wide, 40) == Dimension { 40, 20 }));
  CHECK((pixel_metrics.get_image_size(*wide, 40, 10) == Dimension { 20, 10 }));
  CHECK((pixel_metrics.get_image_size(*wide, 0, 15) == Dimension { 30, 15 }));

  // An image smaller than the bounds keeps its pixel size: nothing upscales.
  auto small = Image::from_rgba(10, 5, std::vector<uint8_t>(10 * 5 * 4, 255));
  CHECK(small);
  CHECK((pixel_metrics.get_image_size(*small, 40, 30) == Dimension { 10, 5 }));

  // The fit never collapses to nothing: a bound below one source pixel still
  // reports a visible 1x1.
  CHECK((pixel_metrics.get_image_size(*wide, 1) == Dimension { 1, 1 }));

  // fit_image keeps the image's display aspect in unit space: on a text
  // screen a cell is twice as tall as wide, so a 4:3 image fits an 80x24
  // cell area as 64x24 cells and covers it as 80x30.
  auto photo = Image::from_rgba(400, 300, std::vector<uint8_t>(400 * 300 * 4, 255));
  CHECK(photo);
  CHECK((fit_image(*photo, { 0, 0, 80, 24 }, ImageScale::FIT, 2.0) == Rectangle { 8, 0, 64, 24 }));
  CHECK((fit_image(*photo, { 0, 0, 80, 24 }, ImageScale::FILL, 2.0) == Rectangle { 0, -3, 80, 30 }));
  CHECK((fit_image(*photo, { 0, 0, 80, 24 }, ImageScale::STRETCH, 2.0) == Rectangle { 0, 0, 80, 24 }));

  // On the pixel screen the units are square.
  CHECK((fit_image(*photo, { 0, 0, 100, 50 }, ImageScale::FIT, 1.0) == Rectangle { 16, 0, 67, 50 }));

  // SCALE_DOWN fits like FIT but stops at the image's own size (one pixel
  // per unit), so a larger area centers the picture instead of enlarging it.
  CHECK((fit_image(*photo, { 0, 0, 1600, 1200 }, ImageScale::SCALE_DOWN, 1.0) == Rectangle { 600, 450, 400, 300 }));
  // A cell backend keeps the FIT result when the image is larger than it.
  CHECK((fit_image(*photo, { 0, 0, 80, 24 }, ImageScale::SCALE_DOWN, 2.0) == Rectangle { 8, 0, 64, 24 }));
}
