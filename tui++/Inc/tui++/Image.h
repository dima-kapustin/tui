#pragma once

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

}
