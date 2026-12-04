#include <tui++/terminal/sixel/SixelEncoder.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

namespace tui {

namespace {

constexpr int BAND_HEIGHT = 6;        // one sixel band covers 6 pixel rows
constexpr int MAX_PALETTE_SIZE = 256; // palette entries per image

struct RGB {
  uint8_t red;
  uint8_t green;
  uint8_t blue;
};

void append_int(std::string &out, unsigned value) {
  char buf[16];
  auto result = std::to_chars(buf, buf + std::size(buf), value);
  out.append(buf, result.ptr);
}

void append_raster_attributes(std::string &out, int width, int height) {
  // DECGRA: `" Pan ; Pad ; Ph ; Pv ` -- Pan/Pad are the pixel aspect ratio
  // (1:1, square pixels), Ph is the horizontal extent (width) and Pv the
  // vertical extent (height), both in pixels. xterm (graphics_sixel.c),
  // Windows Terminal (SixelParser.cpp) and the DEC VT330/VT340 manuals all
  // agree on this order; emitting them swapped made xterm treat every wide
  // image as if it were that many pixels tall, scrolling the window as the
  // image was "written past the bottom line".
  out += "\"1;1;";
  append_int(out, width);
  out += ';';
  append_int(out, height);
}

void append_palette(std::string &out, std::vector<RGB> const &palette) {
  for (auto i = 0; i < int(palette.size()); ++i) {
    // A sixel palette entry is `#Pc;Pu;Px;Py;Pz`: palette index, color
    // coordinate system (2 = RGB), then the three components in the 0..100
    // range. The RGB values are stored here as 0..255 and scaled down,
    // rounded to the nearest 0..100 step (the resolution a terminal restores
    // them with); truncating would push some colors up to three steps away.
    out += '#';
    append_int(out, i);
    out += ";2;";
    append_int(out, (palette[i].red * 100 + 127) / 255);
    out += ';';
    append_int(out, (palette[i].green * 100 + 127) / 255);
    out += ';';
    append_int(out, (palette[i].blue * 100 + 127) / 255);
  }
}

// Emits `count` repetitions of the data char `c`, using the `!N` run-length
// form for runs long enough to make it smaller than the raw chars.
void append_run(std::string &out, int count, char c) {
  if (count <= 3) {
    out.append(std::size_t(count), c);
  } else {
    out += '!';
    append_int(out, count);
    out += c;
  }
}

// Compacts the top `bits` bits of each channel into one dense key: each
// channel contributes bits bits, so a key fits in 3*bits bits (at most 15
// for the 5-bit buckets the lookup table is indexed by).
uint32_t quantize(const uint8_t *rgb, int bits) {
  return (uint32_t(rgb[0] >> (8 - bits)) << (2 * bits)) | //
      (uint32_t(rgb[1] >> (8 - bits)) << bits) | //
      uint32_t(rgb[2] >> (8 - bits));
}

uint32_t quantize(RGB color, int bits) {
  auto rgb = std::array<uint8_t, 3> { color.red, color.green, color.blue };
  return quantize(rgb.data(), bits);
}

// Open-addressing key set (no heap nodes, no per-insert allocation): the
// membership container for the palette passes. Keys are stored +1 so 0 can
// mean "empty slot". Grows by doubling past a 0.7 load factor.
struct KeySet {
  std::vector<uint32_t> keys;
  uint32_t lg2 = 0; // log2 of capacity
  uint32_t count = 0;

  explicit KeySet(size_t capacity_hint) {
    auto need = size_t(1);
    while (need < capacity_hint * 2) {
      need <<= 1;
    }
    this->lg2 = 0;
    while (size_t(1) << this->lg2 < need) {
      ++this->lg2;
    }
    this->keys.assign(size_t(1) << this->lg2, 0);
  }

  static uint32_t hash(uint32_t key) {
    return key * 2654435761u; // Knuth multiplicative
  }

  void rehash() {
    auto old = std::move(this->keys);
    ++this->lg2;
    this->keys.assign(size_t(1) << this->lg2, 0);
    this->count = 0;
    for (auto k : old) {
      if (k != 0) {
        insert(k - 1);
      }
    }
  }

  // Returns true when the key was not present and has been inserted.
  bool insert(uint32_t key) {
    auto k = key + 1;
    auto mask = (uint32_t(1) << this->lg2) - 1;
    for (auto i = hash(k) >> (32 - this->lg2);; i = (i + 1) & mask) {
      if (this->keys[i] == 0) {
        this->keys[i] = k;
        if (++this->count * 10 >= (size_t(1) << this->lg2) * 7) {
          rehash();
        }
        return true;
      }
      if (this->keys[i] == k) {
        return false;
      }
    }
  }
};

// Maps pixels to palette indices by a direct table instead of a hash lookup
// per pixel: palette keys are the top `bits` bits of each channel, so at
// most 2^(3*bits) distinct keys exist. An exact (8-bit) palette keys its
// 5-5-5 bucket table; when two exact colors share a bucket they are rare
// enough to resolve through a short collision list.
struct PaletteMap {
  int bits = 8; // palette key resolution (2..8)

  // Direct table: +1 = palette index, 0 = absent, -1 = collided bucket
  // (only possible for the 5-5-5 table of an exact palette).
  std::vector<int16_t> table;

  // (exact key, palette index) pairs of colors that share one 5-5-5 bucket.
  std::vector<std::pair<uint32_t, int>> collided;

  static int bucket_bits(int bits) {
    return bits < 5 ? bits : 5;
  }

  int lookup(const uint8_t *rgb) const {
    auto q = quantize(rgb, bucket_bits(this->bits));
    auto t = this->table[q];
    if (t != -1) {
      return t == 0 ? 0 : int(t - 1);
    }
    // Collided 5-5-5 bucket (exact palette only): match the exact color.
    auto key = quantize(rgb, 8);
    for (auto &&[k, i] : this->collided) {
      if (k == key) {
        return i;
      }
    }
    return 0;
  }

  // Builds the palette (ordered by first occurrence) and the lookup table
  // for one image. Exact colors are kept while at most MAX_PALETTE_SIZE of
  // them exist (the editor's handful of colors round-trips exactly);
  // otherwise the color resolution is reduced until they fit.
  void build(const uint8_t *rgb, int width, int height, int stride, std::vector<RGB> &palette) {
    // Pass 1: the distinct exact colors of the image, in order of first
    // occurrence. UI pixels are contiguous, so a pixel whose color equals its
    // scan predecessor's shares a key with an already inserted pixel and is
    // skipped without touching the key set (the 4-byte read is safe because
    // only the image's final pixel has no fourth byte).
    auto exact = std::vector<RGB> { };
    auto exact_keys = std::vector<uint32_t> { };
    auto exact_seen = KeySet(256);
    auto prev = uint32_t(1) << 24; // above any masked pixel value
    for (auto y = 0; y < height; ++y) {
      for (auto x = 0; x < width; ++x) {
        auto const *px = rgb + (y * stride + x) * 3;
        uint32_t raw;
        if (y + 1 < height or x + 1 < width) {
          std::memcpy(&raw, px, 4);
          raw &= 0x00FFFFFFu;
        } else {
          raw = quantize(px, 8); // final pixel of the image
        }
        if (raw == prev) {
          continue;
        }
        prev = raw;
        auto key = quantize(px, 8);
        if (exact_seen.insert(key)) {
          exact.emplace_back(px[0], px[1], px[2]);
          exact_keys.push_back(key);
        }
      }
    }

    if (int(exact.size()) <= MAX_PALETTE_SIZE) {
      palette = std::move(exact);
      this->bits = 8;
      build_table(palette, exact_keys);
      return;
    }

    // Pass 2: quantize the exact colors until they fit one palette. Two bits
    // per channel yields at most 64 colors, so the loop always terminates.
    for (this->bits = 5; this->bits >= 2; --this->bits) {
      palette.clear();
      auto keys = std::vector<uint32_t> { };
      keys.reserve(exact.size());
      auto keyed = KeySet(std::min<std::size_t>(exact.size(), std::size_t(1) << (3 * this->bits)));
      for (auto const &color : exact) {
        auto key = quantize(color, this->bits);
        if (keyed.insert(key)) {
          keys.push_back(key);
          palette.push_back(color);
        }
      }
      if (int(palette.size()) <= MAX_PALETTE_SIZE) {
        build_table(palette, keys);
        return;
      }
    }
  }

private:
  void build_table(std::vector<RGB> const &palette, std::vector<uint32_t> const &keys) {
    auto b = bucket_bits(this->bits);
    this->table.assign(size_t(1) << (3 * b), 0);
    this->collided.clear();
    for (auto i = 0; i < int(palette.size()); ++i) {
      if (this->bits == 8) { // exact palette, 5-5-5 bucket table
        auto q = quantize(palette[size_t(i)], 5);
        if (this->table[q] == 0) {
          this->table[q] = int16_t(i + 1);
        } else {
          if (this->table[q] != -1) {
            // The bucket's first color moves to the collision list.
            auto first_key = quantize(palette[this->table[q] - 1], 8);
            this->collided.emplace_back(first_key, this->table[q] - 1);
          }
          this->table[q] = -1;
          this->collided.emplace_back(keys[size_t(i)], i);
        }
      } else {
        this->table[keys[size_t(i)]] = int16_t(i + 1);
      }
    }
  }
};

// Classifies the columns of one band: every pixel's color index is resolved
// once through the direct lookup table and recorded as a row mask per column
// (one mask per palette color). A sixel data char carries a single color, so
// the band is painted with one pass per color, each rewound with `$`.
// Every pixel therefore keeps its exact color, however many colors share a
// column (a 1px glyph line over a background that also holds a border keeps
// all three).
// Records, for every palette color, the row mask per column: the rows where
// the pixel has that color. There is no separate opaque fill: every pixel is
// painted exactly once, by its own color's pass, so a renderer that
// mishandles the fill-then-repaint passes cannot bleed one color into rows
// it does not cover (the old fill painted the gap rows between the editor's
// grid cells with the cell color and depended on a later pass repainting
// them, which Windows Terminal sometimes skipped, leaving a light line).
// `pass_order` lists the palette indices from the most to the least frequent
// color, which compresses best.
void classify_band(PaletteMap const &pm, const uint8_t *rgb, int width, int band_y, int band_height, int stride, int palette_size, std::vector<std::vector<uint8_t>> &color_mask, std::vector<int> &pass_order) {
  auto counts = std::array<int, MAX_PALETTE_SIZE> { };

  // The mask rows are owned by the caller (allocated once per image); each
  // band only zeroes them.
  for (auto &row : color_mask) {
    std::memset(row.data(), 0, std::size_t(width));
  }
  pass_order.resize(std::size_t(palette_size));

  // UI pixels repeat down a column (borders, cell interiors and text runs
  // are taller than one band), so a pixel equal to the one above it shares
  // its palette index and skips the lookup table. The 4-byte read covers the
  // pixel except in the last column, where the fourth byte may lie past the
  // image; there the bytes are assembled by hand with the same little-endian
  // packing, so the comparisons stay consistent.
  auto prev_px = std::vector<uint32_t>(std::size_t(width), uint32_t(1) << 24);
  auto prev_idx = std::vector<uint8_t>(std::size_t(width), 0);
  for (auto x = 0; x < width; ++x) {
    for (auto row = 0; row < band_height; ++row) {
      auto const *px = rgb + ((band_y + row) * stride + x) * 3;
      auto idx = prev_idx[std::size_t(x)];
      uint32_t raw;
      if (x + 1 < width) {
        std::memcpy(&raw, px, 4);
        raw &= 0x00FFFFFFu;
      } else {
        raw = uint32_t(px[0]) | (uint32_t(px[1]) << 8) | (uint32_t(px[2]) << 16);
      }
      if (raw != prev_px[std::size_t(x)]) {
        idx = pm.lookup(px);
        prev_px[std::size_t(x)] = raw;
        prev_idx[std::size_t(x)] = uint8_t(idx);
      }

      color_mask[std::size_t(idx)][std::size_t(x)] |= uint8_t(1 << row);
      ++counts[idx];
    }
  }

  for (auto color = 0; color < palette_size; ++color) {
    pass_order[std::size_t(color)] = color;
  }
  std::sort(pass_order.begin(), pass_order.end(), [&counts](int a, int b) {
    return counts[a] != counts[b] ? counts[a] > counts[b] : a < b;
  });
}

// Emits one band: the band advance, then one pass per color, each pass
// painting only the rows where that color occurs (rewound with `$` between
// the passes). Every pixel is painted exactly once, by its own color, and
// every pass emits exactly one data char per image column, so nothing shifts
// to the right. The image palette is defined once by the caller.
void emit_band(std::string &out, PaletteMap const &pm, const uint8_t *rgb, int width, int band_y, int band_height, int stride, int palette_size, std::vector<std::vector<uint8_t>> &color_mask, std::vector<int> &pass_order) {
  classify_band(pm, rgb, width, band_y, band_height, stride, palette_size, color_mask, pass_order);

  if (band_y > 0) {
    // Carriage return, then advance to the next band row.
    out += "$-";
  }

  auto first = true;
  for (auto color : pass_order) {
    auto const &mask = color_mask[std::size_t(color)];
    auto any = false;
    for (auto x = 0; x < width; ++x) {
      if (mask[x]) {
        any = true;
        break;
      }
    }
    if (not any) {
      continue;
    }

    if (not first) {
      out += '$';
    }
    first = false;
    out += '#';
    append_int(out, color);
    for (auto x = 0; x < width;) {
      auto m = mask[x];
      auto start = x;
      if (m == 0) {
        while (x < width and mask[x] == 0) {
          ++x;
        }
        append_run(out, x - start, '?');
      } else {
        while (x < width and mask[x] == m) {
          ++x;
        }
        append_run(out, x - start, char(0x3F + m));
      }
    }
  }
}

}

std::string SixelEncoder::encode(const uint8_t *rgb, int width, int height, int stride) {
  if (not rgb or width <= 0 or height <= 0) {
    return { };
  }

  std::string out;
  out.reserve(std::size_t(width) * height / 4);

  auto palette = std::vector<RGB> { };
  auto pm = PaletteMap { };
  pm.build(rgb, width, height, stride, palette);

  // The image is emitted with a transparent background (P2=1). Its palette is
  // defined once, before the first band: every band then references those
  // entries, so no color is ever redefined mid-image. Every band is painted
  // with one pass per color (most frequent first), each pass drawing only the
  // rows where that color occurs, rewound with a `$` carriage return between
  // the passes. A pixel is painted exactly once, by its own color, so nothing
  // depends on a later pass repainting an earlier one, and every pass
  // advances exactly one column per image column.

  out += "\x1bP0;1;0q";
  append_raster_attributes(out, width, height);
  append_palette(out, palette);

  auto color_mask = std::vector<std::vector<uint8_t>>(std::size_t(palette.size()), std::vector<uint8_t>(std::size_t(width), 0));
  auto pass_order = std::vector<int> { };
  for (auto band_y = 0; band_y < height; band_y += BAND_HEIGHT) {
    auto band_height = std::min(BAND_HEIGHT, height - band_y);
    emit_band(out, pm, rgb, width, band_y, band_height, stride, int(palette.size()), color_mask, pass_order);
  }

  // ST: end of the DCS.
  out += "\x1b\\";
  return out;
}

}
