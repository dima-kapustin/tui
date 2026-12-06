#include <tui++/terminal/sixel/SixelEncoder.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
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

// Maps pixels to palette indices. An image with at most MAX_PALETTE_SIZE
// distinct colors keeps them all exactly (the UI case: text, its antialiasing
// shades and the window colors). A busier image is reduced by a median cut
// over 5-bit color buckets: a flat white face and a light-gray header stay
// separate entries, unlike a uniform bit reduction where both land in one
// coarse bucket and the first color seen wins. Pixels then take the nearest
// entry; image regions are dithered at the band level (classify_band_dither).
struct PaletteMap {
  bool quantized = false;
  int bits = 8; // exact palettes: 8; quantized: 5-bit bucket cache

  // Exact palette: 5-5-5 bucket table with a collision list.
  std::vector<int16_t> table;
  std::vector<std::pair<uint32_t, int>> collided;

  // Quantized palette: nearest-entry cache per 5-bit bucket (+1; 0 = unset).
  std::vector<int16_t> nearest;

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

  int lookup_nearest(const uint8_t *rgb, std::vector<RGB> const &colors) {
    auto q = quantize(rgb, 5);
    auto &slot = this->nearest[q];
    if (slot == 0) {
      auto r = int((q >> 10) & 31) * 8 + 4;
      auto g = int((q >> 5) & 31) * 8 + 4;
      auto b = int(q & 31) * 8 + 4;
      auto best = 0;
      auto best_distance = std::numeric_limits<int>::max();
      for (auto i = size_t { 0 }; i < colors.size(); ++i) {
        auto dr = r - int(colors[i].red);
        auto dg = g - int(colors[i].green);
        auto db = b - int(colors[i].blue);
        auto distance = dr * dr + dg * dg + db * db;
        if (distance < best_distance) {
          best_distance = distance;
          best = int(i);
          if (distance == 0) {
            break;
          }
        }
      }
      slot = int16_t(best + 1);
    }
    return slot - 1;
  }

  // Builds the palette (exact colors in first-occurrence order, or the
  // median-cut representative colors) for one image.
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
        if (exact_seen.insert(quantize(px, 8))) {
          if (int(exact.size()) == MAX_PALETTE_SIZE) {
            this->build_quantized(rgb, width, height, stride, palette);
            return;
          }
          exact.emplace_back(px[0], px[1], px[2]);
          exact_keys.push_back(quantize(px, 8));
        }
      }
    }

    palette = std::move(exact);
    this->bits = 8;
    this->quantized = false;
    this->build_table(palette, exact_keys);
  }

private:
  void build_quantized(const uint8_t *rgb, int width, int height, int stride, std::vector<RGB> &palette) {
    struct Bucket {
      uint32_t count = 0;
      uint64_t red = 0, green = 0, blue = 0;
    };
    struct Entry {
      uint64_t red, green, blue;
      uint32_t count;
      uint8_t r, g, b;
    };
    struct Box {
      size_t begin, end;
      uint64_t count = 0;
      uint8_t rmin = 255, rmax = 0, gmin = 255, gmax = 0, bmin = 255, bmax = 0;
    };

    this->quantized = true;
    this->nearest.assign(size_t(1) << 15, 0);

    // The 5-bit histogram: each bucket keeps the sums so its representative
    // is the weighted average of the exact colors in it.
    auto buckets = std::vector<Bucket>(size_t(1) << 15);
    for (auto y = 0; y < height; ++y) {
      for (auto x = 0; x < width; ++x) {
        auto const *px = rgb + (y * stride + x) * 3;
        auto &bucket = buckets[quantize(px, 5)];
        ++bucket.count;
        bucket.red += px[0];
        bucket.green += px[1];
        bucket.blue += px[2];
      }
    }

    auto entries = std::vector<Entry> { };
    entries.reserve(size_t(1) << 12);
    for (auto const &bucket : buckets) {
      if (bucket.count == 0) {
        continue;
      }
      auto round = [&](uint64_t sum) {
        return uint8_t((sum + bucket.count / 2) / bucket.count);
      };
      entries.push_back({ bucket.red, bucket.green, bucket.blue, bucket.count, round(bucket.red), round(bucket.green), round(bucket.blue) });
    }

    if (entries.size() <= MAX_PALETTE_SIZE) {
      palette.clear();
      for (auto const &entry : entries) {
        palette.push_back(RGB { entry.r, entry.g, entry.b });
      }
      return;
    }

    // Median cut: split the box with the most pixels along its widest channel
    // until there are MAX_PALETTE_SIZE boxes. A flat color (a white face, a
    // header band) occupies its own bucket and stays its own box, so it keeps
    // an entry of its own even when a busy image shares the palette.
    auto fill = [&entries](Box &box) {
      box.count = 0;
      box.rmin = box.gmin = box.bmin = 255;
      box.rmax = box.gmax = box.bmax = 0;
      for (auto i = box.begin; i < box.end; ++i) {
        auto const &entry = entries[i];
        box.count += entry.count;
        box.rmin = std::min(box.rmin, entry.r);
        box.rmax = std::max(box.rmax, entry.r);
        box.gmin = std::min(box.gmin, entry.g);
        box.gmax = std::max(box.gmax, entry.g);
        box.bmin = std::min(box.bmin, entry.b);
        box.bmax = std::max(box.bmax, entry.b);
      }
    };

    auto boxes = std::vector<Box> { Box { 0, entries.size() } };
    fill(boxes[0]);
    while (boxes.size() < MAX_PALETTE_SIZE) {
      auto best = boxes.size();
      auto best_count = uint64_t { 0 };
      for (auto i = size_t { 0 }; i < boxes.size(); ++i) {
        auto const &box = boxes[i];
        if (box.end - box.begin > 1 and box.count > best_count and (box.rmax > box.rmin or box.gmax > box.gmin or box.bmax > box.bmin)) {
          best = i;
          best_count = box.count;
        }
      }
      if (best == boxes.size()) {
        break;
      }

      auto &box = boxes[best];
      auto red_range = int(box.rmax) - int(box.rmin);
      auto green_range = int(box.gmax) - int(box.gmin);
      auto blue_range = int(box.bmax) - int(box.bmin);
      auto channel = red_range >= green_range and red_range >= blue_range ? 0 : (green_range >= blue_range ? 1 : 2);
      std::sort(entries.begin() + std::ptrdiff_t(box.begin), entries.begin() + std::ptrdiff_t(box.end), [channel](Entry const &a, Entry const &b) {
        return channel == 0 ? a.r < b.r : (channel == 1 ? a.g < b.g : a.b < b.b);
      });

      auto half = box.count / 2;
      auto split = box.begin + 1;
      auto cumulative = uint64_t { 0 };
      for (auto i = box.begin; i + 1 < box.end; ++i) {
        cumulative += entries[i].count;
        split = i + 1;
        if (cumulative >= half) {
          break;
        }
      }
      if (split <= box.begin or split >= box.end) {
        break;
      }

      auto left = Box { box.begin, split };
      auto right = Box { split, box.end };
      fill(left);
      fill(right);
      boxes[best] = left;
      boxes.push_back(right);
    }

    palette.clear();
    palette.reserve(boxes.size());
    for (auto const &box : boxes) {
      if (box.count == 0) {
        continue;
      }
      uint64_t red = 0, green = 0, blue = 0;
      for (auto i = box.begin; i < box.end; ++i) {
        red += entries[i].red;
        green += entries[i].green;
        blue += entries[i].blue;
      }
      palette.push_back(RGB {
          uint8_t((red + box.count / 2) / box.count),
          uint8_t((green + box.count / 2) / box.count),
          uint8_t((blue + box.count / 2) / box.count),
      });
    }
  }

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

// The image rectangle test the dither pass uses: at most a few regions, so a
// linear scan is cheaper than any index.
bool contains(std::vector<Rectangle> const &regions, int x, int y) {
  for (auto const &region : regions) {
    if (x >= region.x and x < region.right() and y >= region.y and y < region.bottom()) {
      return true;
    }
  }
  return false;
}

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

void classify_band_dither(PaletteMap &pm, std::vector<RGB> const &palette, const uint8_t *rgb, int width, int band_y, int band_height, int stride, int height, std::vector<std::vector<uint8_t>> &color_mask, std::vector<int> &pass_order, std::vector<Rectangle> const &regions, std::vector<int> &err_cur, std::vector<int> &err_next) {
  auto counts = std::array<int, MAX_PALETTE_SIZE> { };
  for (auto &row : color_mask) {
    std::memset(row.data(), 0, std::size_t(width));
  }
  pass_order.resize(palette.size());
  auto dither = not regions.empty();

  // Row-major, serpentine Floyd-Steinberg. Only image pixels are adjusted;
  // a text pixel keeps the plain nearest entry, so the error the image
  // produces never turns glyph edges into noise.
  for (auto row = 0; row < band_height; ++row) {
    auto y = band_y + row;
    auto left_to_right = (y % 2) == 0;
    auto direction = left_to_right ? 1 : -1;
    for (auto step = 0; step < width; ++step) {
      auto x = left_to_right ? step : width - 1 - step;
      auto const *px = rgb + (y * stride + x) * 3;
      auto index = 0;
      if (dither and contains(regions, x, y)) {
        auto adjusted = std::array<int, 3> { };
        auto color = std::array<uint8_t, 3> { };
        for (auto channel = 0; channel < 3; ++channel) {
          adjusted[std::size_t(channel)] = std::clamp(int(px[channel]) + err_cur[std::size_t(3 * x + channel)], 0, 255);
          color[std::size_t(channel)] = uint8_t(adjusted[std::size_t(channel)]);
        }
        index = pm.lookup_nearest(color.data(), palette);
        auto const &entry = palette[std::size_t(index)];
        auto error = std::array<int, 3> { adjusted[0] - int(entry.red), adjusted[1] - int(entry.green), adjusted[2] - int(entry.blue) };
        auto distribute = [&](int dx, int dy, int weight) {
          if (dx < 0 or dx >= width) {
            return;
          }
          auto *dst = dy == 0 ? err_cur.data() : err_next.data();
          for (auto channel = 0; channel < 3; ++channel) {
            dst[std::size_t(3 * dx + channel)] += error[std::size_t(channel)] * weight / 16;
          }
        };
        distribute(x + direction, 0, 7);
        if (y + 1 < height) {
          distribute(x - direction, 1, 3);
          distribute(x, 1, 5);
          distribute(x + direction, 1, 1);
        }
      } else {
        index = pm.lookup_nearest(px, palette);
      }

      color_mask[std::size_t(index)][std::size_t(x)] |= uint8_t(1 << row);
      ++counts[std::size_t(index)];
    }

    std::swap(err_cur, err_next);
    std::fill(err_next.begin(), err_next.end(), 0);
  }

  for (auto color = 0; color < int(palette.size()); ++color) {
    pass_order[std::size_t(color)] = color;
  }
  std::sort(pass_order.begin(), pass_order.end(), [&counts](int a, int b) {
    return counts[std::size_t(a)] != counts[std::size_t(b)] ? counts[std::size_t(a)] > counts[std::size_t(b)] : a < b;
  });
}

// Emits one band: the band advance, then one pass per color, each pass
// painting only the rows where that color occurs (rewound with `$` between
// the passes). Every pixel is painted exactly once, by its own color, and
// every pass emits exactly one data char per image column, so nothing shifts
// to the right. The image palette is defined once by the caller.
void emit_band(std::string &out, PaletteMap &pm, std::vector<RGB> const &palette, const uint8_t *rgb, int width, int band_y, int band_height, int stride, int height, std::vector<Rectangle> const &regions, std::vector<std::vector<uint8_t>> &color_mask, std::vector<int> &pass_order, std::vector<int> &err_cur, std::vector<int> &err_next) {
  if (pm.quantized) {
    classify_band_dither(pm, palette, rgb, width, band_y, band_height, stride, height, color_mask, pass_order, regions, err_cur, err_next);
  } else {
    classify_band(pm, rgb, width, band_y, band_height, stride, int(palette.size()), color_mask, pass_order);
  }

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
  return encode(rgb, width, height, stride, { });
}

std::string SixelEncoder::encode(const uint8_t *rgb, int width, int height, int stride, std::vector<Rectangle> const &dither_regions) {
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
  auto err_cur = std::vector<int> { };
  auto err_next = std::vector<int> { };
  if (pm.quantized) {
    err_cur.assign(std::size_t(width) * 3, 0);
    err_next.assign(std::size_t(width) * 3, 0);
  }
  for (auto band_y = 0; band_y < height; band_y += BAND_HEIGHT) {
    auto band_height = std::min(BAND_HEIGHT, height - band_y);
    emit_band(out, pm, palette, rgb, width, band_y, band_height, stride, height, dither_regions, color_mask, pass_order, err_cur, err_next);
  }

  // ST: end of the DCS.
  out += "\x1b\\";
  return out;
}

}
