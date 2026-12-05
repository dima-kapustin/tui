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
constexpr unsigned char FONT_DATA[] = {
#embed "../../../../assets/fonts/DejaVuSansMono.ttf"
};

constexpr std::size_t MAX_CACHED_GLYPHS = 4096;

// PixelTextMetrics measures a line twice as tall as the glyph is wide.
constexpr int LINE_HEIGHT_FACTOR = 2;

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

void embolden(GlyphMask &mask) {
  for (auto y = 0; y < mask.height; ++y) {
    auto *row = mask.coverage.data() + std::size_t(y) * mask.width;
    for (auto x = mask.width - 1; x > 0; --x) {
      row[x] = std::max(row[x], row[x - 1]);
    }
  }
}

// Shifts the top rows right so the glyph leans forward; the cell's left edge
// clips the shear.
void italicize(GlyphMask &mask, int size) {
  if (mask.width <= 0 or mask.height <= 0) {
    return;
  }
  auto shear_max = std::max(1, size / 4);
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
  int levels = 8;
  // Input coverage -> darkened coverage, one entry per 8-bit value. Identity
  // when the percent is 0.
  std::array<uint8_t, 256> darken { };
  int advance = 0; // font units of one advance
  int ascent = 0;  // font units above the baseline
  int descent = 0; // font units below the baseline, positive
  std::unordered_map<uint64_t, GlyphMask> cache;
};

SixelFont::SixelFont(int levels, int stem_darkening) :
    impl(std::make_unique<Impl>()) {
  this->impl->levels = std::clamp(levels, 0, 255);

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
    auto scale = float(line > 0 ? std::min(advance_scale, double(LINE_HEIGHT_FACTOR * size) / line) : advance_scale);

    auto width = 0, height = 0, xoff = 0, yoff = 0;
    auto *bitmap = stbtt_GetGlyphBitmap(&this->impl->face, scale, scale, glyph, &width, &height, &xoff, &yoff);
    if (bitmap and width > 0 and height > 0) {
      mask.width = width;
      mask.height = height;
      mask.coverage.assign(bitmap, bitmap + std::size_t(width) * height);
      mask.left = xoff;
      mask.top = int(std::lround(this->impl->ascent * scale)) + yoff;
    }
    if (bitmap) {
      stbtt_FreeBitmap(bitmap, nullptr);
    }

    auto shear = italic ? std::max(1, size / 4) : 0;
    grow(mask, size, (bold ? 1 : 0) + shear);
    if (bold) {
      embolden(mask);
    }
    if (italic) {
      italicize(mask, size);
    }
  }

  quantize(mask.coverage, this->impl->levels);
  for (auto &value : mask.coverage) {
    value = this->impl->darken[value];
  }
  return cache.emplace(key, std::move(mask)).first->second;
}

}
