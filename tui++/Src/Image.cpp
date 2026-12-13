#include <tui++/Image.h>

#define STB_IMAGE_IMPLEMENTATION
// C linkage ignores namespaces, so the implementation is also internal to this
// translation unit: a consumer may link its own stb_image without a clash.
#define STB_IMAGE_STATIC
#include "third_party/stb_image_namespaced.h"

#include <algorithm>
#include <cmath>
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
  file.seekg(0, std::ios::end);
  auto const end = std::streamoff(file.tellg());
  file.clear();
  if (end > std::streamoff(std::numeric_limits<int>::max())) {
    return { };
  }
  if (end > 0) {
    auto bytes = std::string(std::size_t(end), '\0');
    file.seekg(0);
    if (not file.read(bytes.data(), std::streamsize(bytes.size()))) {
      return { };
    }
    return from_bytes(bytes);
  }
  // tellg could not report a size (a pipe or a procfs file): read to EOF.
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
  auto const *data = reinterpret_cast<third_party::stbi_uc const *>(bytes.data());
  if (not third_party::stbi_info_from_memory(data, int(bytes.size()), &width, &height, &channels)) {
    return { };
  }
  // A corrupt or hostile header must not ask for an enormous allocation.
  if (width <= 0 or height <= 0 or width > MAX_IMAGE_SIDE or height > MAX_IMAGE_SIDE) {
    return { };
  }

  // stb asks for four channels, so the buffer is RGBA whatever the file holds.
  auto *decoded = third_party::stbi_load_from_memory(data, int(bytes.size()), &width, &height, &channels, 4);
  if (not decoded) {
    return { };
  }
  auto rgba = std::vector<uint8_t> { decoded, decoded + std::size_t(width) * std::size_t(height) * 4 };
  third_party::stbi_image_free(decoded);
  // The constructor is private; std::make_shared cannot call it.
  return std::shared_ptr<Image> { new Image { width, height, std::move(rgba) } };
}

std::shared_ptr<Image> Image::from_rgba(int width, int height, std::vector<uint8_t> rgba) {
  if (width <= 0 or height <= 0 or rgba.size() != std::size_t(width) * std::size_t(height) * 4) {
    return { };
  }
  // The constructor is private; std::make_shared cannot call it.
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

Rectangle fit_image(Image const &image, Rectangle const &area, ImageScale scale, double unit_aspect) {
  if (scale == ImageScale::STRETCH or area.empty() or image.get_width() <= 0 or image.get_height() <= 0) {
    return area;
  }

  // The display aspect of a w x h unit rectangle is w / (h * unit_aspect);
  // matching the image's width / height gives w / h = image_aspect * unit_aspect.
  auto const aspect = double(image.get_width()) / double(image.get_height()) * std::max(unit_aspect, 0.001);
  auto width = double(area.width);
  auto height = double(area.height);
  auto const wider = width / height > aspect;
  if (scale != ImageScale::FILL ? wider : not wider) {
    width = height * aspect;
  } else {
    height = width / aspect;
  }

  if (scale == ImageScale::SCALE_DOWN) {
    // The image's own size in area units: one image pixel per unit across,
    // with `aspect` carrying the unit aspect into the height.
    auto const natural_width = double(image.get_width());
    if (width > natural_width) {
      width = natural_width;
      height = natural_width / aspect;
    }
  }

  auto scaled_width = std::max(1, int(std::lround(width)));
  auto scaled_height = std::max(1, int(std::lround(height)));
  return { area.x + (area.width - scaled_width) / 2, area.y + (area.height - scaled_height) / 2, scaled_width, scaled_height };
}

}
