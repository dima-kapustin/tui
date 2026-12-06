#include <tui++/Image.h>

#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"

#include <cstddef>
#include <fstream>
#include <iterator>
#include <limits>

namespace tui {

namespace {

// A decoded image larger than this per side is rejected: a corrupt or hostile
// header must not ask for an enormous allocation.
constexpr int MAX_IMAGE_SIDE = 16384;

}

std::shared_ptr<Image> Image::load(std::string const &path) {
  auto file = std::ifstream { path, std::ios::binary };
  if (not file) {
    return { };
  }
  auto bytes = std::string { std::istreambuf_iterator<char> { file }, std::istreambuf_iterator<char> { } };
  return from_bytes(bytes);
}

std::shared_ptr<Image> Image::from_bytes(std::string_view bytes) {
  if (bytes.empty() or bytes.size() > std::size_t(std::numeric_limits<int>::max())) {
    return { };
  }

  auto width = 0;
  auto height = 0;
  auto channels = 0;
  auto const *data = reinterpret_cast<stbi_uc const *>(bytes.data());
  if (not stbi_info_from_memory(data, int(bytes.size()), &width, &height, &channels)) {
    return { };
  }
  // A corrupt or hostile header must not ask for an enormous allocation.
  if (width <= 0 or height <= 0 or width > MAX_IMAGE_SIDE or height > MAX_IMAGE_SIDE) {
    return { };
  }

  // stb asks for four channels, so the buffer is RGBA whatever the file holds.
  auto *decoded = stbi_load_from_memory(data, int(bytes.size()), &width, &height, &channels, 4);
  if (not decoded) {
    return { };
  }
  auto rgba = std::vector<uint8_t> { decoded, decoded + std::size_t(width) * std::size_t(height) * 4 };
  stbi_image_free(decoded);
  return std::shared_ptr<Image> { new Image { width, height, std::move(rgba) } };
}

std::shared_ptr<Image> Image::from_rgba(int width, int height, std::vector<uint8_t> rgba) {
  if (width <= 0 or height <= 0 or rgba.size() != std::size_t(width) * std::size_t(height) * 4) {
    return { };
  }
  return std::shared_ptr<Image> { new Image { width, height, std::move(rgba) } };
}

bool Image::has_alpha() const {
  for (auto i = std::size_t { 3 }; i < this->pixels.size(); i += 4) {
    if (this->pixels[i] != 255) {
      return true;
    }
  }
  return false;
}

}
