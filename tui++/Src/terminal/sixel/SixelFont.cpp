#include <tui++/terminal/sixel/SixelFont.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

// stb_truetype parses and rasterizes the embedded outline face. The outline
// pipeline matches ImageMagick's text path: an 8-bit coverage bitmap produced
// at the requested pixel size, composited by the screen with the fill color.
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace tui {

namespace {

// DejaVu Sans Mono, (c) the DejaVu authors, Bitstream Vera / public-domain
// additions; see assets/fonts/LICENSE.txt. Embedded so every executable is
// self-contained, like the static runtime.
//
// #embed is specified in C23 and adopted for C++26 (P1967). Clang 23.1.5
// implements it as the C23 feature and enables it in C++ as an extension, so
// it works but reports "#embed is a Clang extension [-Wc23-extensions]" (an
// error under -pedantic-errors); GCC 16 takes it as standard. Suppress that
// one diagnostic around the directive only.
#if defined(__clang__)
# pragma clang diagnostic push
# pragma clang diagnostic ignored "-Wc23-extensions"
#endif
constexpr unsigned char FONT_DATA[] = {
#embed "../../../../assets/fonts/DejaVuSansMono.ttf"
};
#if defined(__clang__)
# pragma clang diagnostic pop
#endif

constexpr std::size_t MAX_CACHED_GLYPHS = 4096;

// SixelTextMetrics measures a line twice as tall as the glyph is wide.
constexpr int LINE_HEIGHT_FACTOR = 2;

// The rasterizer samples a glyph at this multiple of the pixel size and the
// mask is box-filtered down. At the cell's small pixel size the one-sample
// coverage leaves stems and diagonals coarse; the supersampled mask gives the
// compositor the sub-pixel coverage it quantizes.
constexpr int OVERSAMPLE = 4;

// `value / OVERSAMPLE` rounded down and up (a glyph's bearings may be
// negative).
int block_floor(int value) {
  return value >= 0 ? value / OVERSAMPLE : -((-value + OVERSAMPLE - 1) / OVERSAMPLE);
}

int block_ceil(int value) {
  return value >= 0 ? (value + OVERSAMPLE - 1) / OVERSAMPLE : -((-value) / OVERSAMPLE);
}

// Box-filters a high-resolution coverage bitmap into one target-size pixel per
// OVERSAMPLE x OVERSAMPLE block. The blocks are aligned to the pen's pixel
// grid, so the mask keeps the bearing and the baseline it had before
// supersampling; `top` is the line box's top above the baseline, in target
// pixels.
GlyphMask downsample(uint8_t const *bitmap, int width, int height, int xoff, int yoff, int top) {
  GlyphMask mask;
  auto left = block_floor(xoff);
  auto upper = block_floor(yoff);
  auto blocks_width = block_ceil(xoff + width) - left;
  auto blocks_height = block_ceil(yoff + height) - upper;
  if (blocks_width <= 0 or blocks_height <= 0) {
    return mask;
  }

  auto sums = std::vector<int>(std::size_t(blocks_width) * blocks_height, 0);
  for (auto y = 0; y < height; ++y) {
    auto block_y = block_floor(y + yoff) - upper;
    auto *row = sums.data() + std::size_t(block_y) * blocks_width;
    auto const *src = bitmap + std::size_t(y) * width;
    for (auto x = 0; x < width; ++x) {
      row[block_floor(x + xoff) - left] += src[x];
    }
  }

  mask.width = blocks_width;
  mask.height = blocks_height;
  mask.left = left;
  mask.top = top + upper;
  mask.coverage.resize(sums.size());
  auto const area = OVERSAMPLE * OVERSAMPLE;
  for (auto i = std::size_t { 0 }; i < sums.size(); ++i) {
    mask.coverage[i] = uint8_t((sums[i] + area / 2) / area);
  }
  return mask;
}

// Grows the mask to the right by up to `extra` columns, staying inside the
// glyph's cell (from its left bearing to the advance). The tight raster bounds
// would otherwise clip the column BOLD adds and the shear ITALIC applies.
void grow(GlyphMask &mask, int size, int extra) {
  if (mask.height <= 0) {
    return;
  }
  auto cell_width = std::max(size - mask.left, 0);
  auto width = std::min(mask.width + extra, cell_width);
  if (width <= mask.width) {
    return;
  }

  auto coverage = std::vector<uint8_t>(std::size_t(width) * mask.height, 0);
  for (auto y = 0; y < mask.height; ++y) {
    std::copy_n(mask.coverage.data() + std::size_t(y) * mask.width, mask.width, coverage.data() + std::size_t(y) * width);
  }
  mask.coverage = std::move(coverage);
  mask.width = width;
}

void embolden(GlyphMask &mask, int thickness) {
  for (auto y = 0; y < mask.height; ++y) {
    auto *row = mask.coverage.data() + std::size_t(y) * mask.width;
    for (auto x = mask.width - 1; x >= 0; --x) {
      auto value = row[x];
      for (auto k = 1; k <= thickness and x >= k; ++k) {
        value = std::max(value, row[x - k]);
      }
      row[x] = value;
    }
  }
}

// Shifts the top rows right so the glyph leans forward by up to `shear_max`
// columns; the cell's left edge clips the shear.
void italicize(GlyphMask &mask, int shear_max) {
  if (mask.width <= 0 or mask.height <= 0) {
    return;
  }
  auto shear_range = std::max(1, mask.height - 1);
  auto sheared = std::vector<uint8_t>(mask.coverage.size(), 0);
  for (auto y = 0; y < mask.height; ++y) {
    auto shift = (mask.height - 1 - y) * shear_max / shear_range;
    auto const *src = mask.coverage.data() + std::size_t(y) * mask.width;
    auto *dst = sheared.data() + std::size_t(y) * mask.width;
    for (auto x = shift; x < mask.width; ++x) {
      dst[x] = src[x - shift];
    }
  }
  mask.coverage = std::move(sheared);
}

// Quantizes 8-bit coverage to `levels` shades (0 or 1 keeps only full ink),
// bounding the distinct blend colors the encoder's palette must hold.
void quantize(std::vector<uint8_t> &coverage, int levels) {
  if (levels <= 1) {
    for (auto &value : coverage) {
      value = value >= 128 ? 255 : 0;
    }
  } else if (levels < 255) {
    for (auto &value : coverage) {
      auto level = int(value) * levels / 256; // 0 .. levels-1
      value = uint8_t(level * 255 / (levels - 1));
    }
  }
}

}

struct SixelFont::Impl {
  stbtt_fontinfo face { };
  bool has_face = false;
  int levels = 16;
  double unit_aspect = 1.0;
  // Input coverage -> darkened coverage, one entry per 8-bit value. Identity
  // when the percent is 0.
  std::array<uint8_t, 256> darken { };
  int advance = 0; // font units of one advance
  int ascent = 0;  // font units above the baseline
  int descent = 0; // font units below the baseline, positive
  std::unordered_map<uint64_t, GlyphMask> cache;
};

SixelFont::SixelFont(int levels, int stem_darkening, double unit_aspect) :
    impl(std::make_unique<Impl>()) {
  this->impl->levels = std::clamp(levels, 0, 255);
  this->impl->unit_aspect = std::clamp(unit_aspect, 0.25, 4.0);

  // A gamma below 1 lifts the partial coverage the stem's edge pixels get
  // without touching the advance or the cell: full ink and blank stay put.
  auto const darkening = std::clamp(stem_darkening, 0, 100);
  auto const gamma = 1.0 + darkening / 100.0;
  for (auto v = 0; v < 256; ++v) {
    auto value = std::pow(v / 255.0, 1.0 / gamma);
    this->impl->darken[v] = uint8_t(std::lround(value * 255));
  }

  auto offset = stbtt_GetFontOffsetForIndex(FONT_DATA, 0);
  this->impl->has_face = offset >= 0 and stbtt_InitFont(&this->impl->face, FONT_DATA, offset) != 0;
  if (this->impl->has_face) {
    stbtt_GetFontVMetrics(&this->impl->face, &this->impl->ascent, &this->impl->descent, nullptr);
    this->impl->descent = -this->impl->descent;

    int advance = 0, bearing = 0;
    stbtt_GetCodepointHMetrics(&this->impl->face, 'M', &advance, &bearing);
    // Without a positive advance the face cannot define the cell; glyphs stay
    // empty and has_face reports the failure.
    this->impl->has_face = advance > 0;
    this->impl->advance = advance;
  }
}

SixelFont::~SixelFont() = default;

bool SixelFont::has_face() const {
  return this->impl->has_face;
}

GlyphMask const& SixelFont::get(char32_t code, int size, Font::Style style) {
  size = std::max(size, 1);
  auto bold = bool(style & Font::BOLD);
  auto italic = bool(style & Font::ITALIC);
  auto key = (uint64_t(code) << 32) | (uint64_t(bold) << 31) | (uint64_t(italic) << 30) | uint64_t(size);

  auto &cache = this->impl->cache;
  if (auto it = cache.find(key); it != cache.end()) {
    return it->second;
  }
  if (cache.size() >= MAX_CACHED_GLYPHS) {
    cache.clear();
  }

  auto mask = GlyphMask { };
  if (this->impl->has_face) {
    // Glyph 0 is the face's .notdef: the box it draws for a code it lacks.
    auto glyph = stbtt_FindGlyphIndex(&this->impl->face, int(code));

    auto advance_scale = double(size) / this->impl->advance;
    auto line = double(this->impl->ascent + this->impl->descent);
    auto const scale_x = float(advance_scale);
    auto const natural_y = advance_scale / this->impl->unit_aspect;
    auto const scale_y = float(line > 0 ? std::min(natural_y, double(LINE_HEIGHT_FACTOR * size) / line) : natural_y);

    auto width = 0, height = 0, xoff = 0, yoff = 0;
    auto *bitmap = stbtt_GetGlyphBitmap(&this->impl->face, scale_x * OVERSAMPLE, scale_y * OVERSAMPLE, glyph, &width, &height, &xoff, &yoff);

    // The style transforms run on the supersampled mask and are filtered down
    // with it: a bold stem and an italic edge come out at a fraction of a
    // pixel instead of the whole target pixel a target-size transform adds.
    auto high = GlyphMask { };
    if (bitmap and width > 0 and height > 0) {
      high.width = width;
      high.height = height;
      high.coverage.assign(bitmap, bitmap + std::size_t(width) * height);
      high.left = xoff;
      high.top = yoff;
    }
    if (bitmap) {
      stbtt_FreeBitmap(bitmap, nullptr);
    }

    if (high.width > 0) {
      auto bold_thickness = bold ? OVERSAMPLE : 0;
      auto shear = italic ? std::max(OVERSAMPLE, size * OVERSAMPLE / 4) : 0;
      grow(high, size * OVERSAMPLE, bold_thickness + shear);
      if (bold) {
        embolden(high, bold_thickness);
      }
      if (italic) {
        italicize(high, shear);
      }
      auto top = int(std::lround(this->impl->ascent * scale_y));
      mask = downsample(high.coverage.data(), high.width, high.height, high.left, high.top, top);
    }
  }

  quantize(mask.coverage, this->impl->levels);
  for (auto &value : mask.coverage) {
    value = this->impl->darken[value];
  }
  return cache.emplace(key, std::move(mask)).first->second;
}

}
