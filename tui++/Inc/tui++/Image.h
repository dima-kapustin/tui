#pragma once

#include <tui++/Rectangle.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui {

// A decoded picture: RGBA bytes in row-major order, four per pixel.
//
//   - The resource is shared and immutable, so a component can hand the same
//     image to the screen on every paint without copying the pixels.
class Image {
  int width;
  int height;
  std::vector<uint8_t> pixels;

  Image(int width, int height, std::vector<uint8_t> pixels) :
      width(width), height(height), pixels(std::move(pixels)) {
  }

public:
  // Decodes the image file at `path`; null when it cannot be read or stb has
  // no decoder for its format.
  static std::shared_ptr<Image> load(std::string const &path);

  // Decodes an in-memory image; null when the bytes are empty, invalid, or
  // declare an absurd size.
  static std::shared_ptr<Image> from_bytes(std::string_view bytes);

  // Wraps an RGBA buffer; null unless the byte count is exactly
  // width * height * 4 and both dimensions are positive.
  static std::shared_ptr<Image> from_rgba(int width, int height, std::vector<uint8_t> rgba);

  int get_width() const {
    return this->width;
  }

  int get_height() const {
    return this->height;
  }

  // RGBA, row-major.
  std::vector<uint8_t> const& get_pixels() const {
    return this->pixels;
  }

  // True when any pixel is not fully opaque.
  bool has_alpha() const;
};

// How an image is scaled into a destination rectangle.
enum class ImageScale {
  // Fills the rectangle exactly; the image's aspect ratio is not preserved.
  STRETCH,
  // The largest rectangle with the image's aspect ratio that fits inside.
  FIT,
  // FIT, but never larger than one image pixel per unit: a small image stays
  // at its own size, centered, instead of being enlarged.
  SCALE_DOWN,
  // The smallest rectangle with the image's aspect ratio that covers the
  // rectangle; the overflow is clipped by the Graphics clip rectangle.
  FILL
};

// Scales `image` into `area`, centered.
//   - `unit_aspect` is the height of one screen unit relative to its width
//     (two for a text cell, one for a pixel), so the image keeps its display
//     aspect ratio in the unit grid.
//   - STRETCH returns `area`; FIT and FILL keep the image's aspect ratio and
//     never return a zero width or height.
Rectangle fit_image(Image const &image, Rectangle const &area, ImageScale scale, double unit_aspect = 1.0);

}
