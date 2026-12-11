#include <tui++/terminal/text/TextImageEncoder.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace tui {

namespace {

constexpr int SAMPLE_COLUMNS = 4;
constexpr int SAMPLE_ROWS = 8;
constexpr int SAMPLES = SAMPLE_COLUMNS * SAMPLE_ROWS;

struct Glyph {
  char32_t code;
  uint32_t ink;
  bool safe;
};

// Bit `y * SAMPLE_COLUMNS + x` is set where the glyph paints.
constexpr uint32_t painted(int x0, int y0, int x1, int y1) {
  auto mask = uint32_t { 0 };
  for (auto y = y0; y < y1; ++y) {
    for (auto x = x0; x < x1; ++x) {
      mask |= uint32_t { 1 } << (y * SAMPLE_COLUMNS + x);
    }
  }
  return mask;
}

constexpr uint32_t columns(int x0, int x1) {
  return painted(x0, 0, x1, SAMPLE_ROWS);
}

constexpr uint32_t rows(int y0, int y1) {
  return painted(0, y0, SAMPLE_COLUMNS, y1);
}

constexpr uint32_t light_shade() {
  auto mask = uint32_t { 0 };
  for (auto y = 0; y < SAMPLE_ROWS; y += 2) {
    for (auto x = 0; x < SAMPLE_COLUMNS; x += 2) {
      mask |= uint32_t { 1 } << (y * SAMPLE_COLUMNS + x);
    }
  }
  return mask;
}

constexpr uint32_t medium_shade() {
  auto mask = uint32_t { 0 };
  for (auto y = 0; y < SAMPLE_ROWS; ++y) {
    for (auto x = 0; x < SAMPLE_COLUMNS; ++x) {
      if ((x + y) % 2 == 0) {
        mask |= uint32_t { 1 } << (y * SAMPLE_COLUMNS + x);
      }
    }
  }
  return mask;
}

// The glyphs are matched by their masks, not interpreted: each mask
// approximates the ink a terminal font draws for the code point on a 4x8
// grid. `safe` marks the symbols the toolkit's text theme already relies on
// (Symbols.h: the block shades and the light box drawing) plus the half
// blocks; the eighth blocks, quadrants and small square are the full set and
// show the terminal's placeholder on a font that lacks them.
constexpr auto GLYPHS = std::array<Glyph, 38> { {
    { U' ', 0, true },
    { U'█', ~uint32_t { 0 }, true },
    { U'▔', rows(0, 1), false },
    { U'▁', rows(7, 8), false },
    { U'▂', rows(6, 8), false },
    { U'▃', rows(5, 8), false },
    { U'▄', rows(4, 8), true },
    { U'▅', rows(3, 8), false },
    { U'▆', rows(2, 8), false },
    { U'▇', rows(1, 8), false },
    { U'▀', rows(0, 4), true },
    { U'▌', columns(0, 2), true },
    { U'▐', columns(2, 4), true },
    { U'▘', painted(0, 0, 2, 4), false },
    { U'▝', painted(2, 0, 4, 4), false },
    { U'▖', painted(0, 4, 2, 8), false },
    { U'▗', painted(2, 4, 4, 8), false },
    { U'▚', painted(0, 0, 2, 4) | painted(2, 4, 4, 8), false },
    { U'▞', painted(2, 0, 4, 4) | painted(0, 4, 2, 8), false },
    { U'▙', painted(0, 0, 2, 4) | painted(0, 4, 4, 8), false },
    { U'▛', painted(0, 0, 4, 4) | painted(0, 4, 2, 8), false },
    { U'▜', painted(0, 0, 4, 4) | painted(2, 4, 4, 8), false },
    { U'▟', painted(2, 0, 4, 4) | painted(0, 4, 4, 8), false },
    { U'░', light_shade(), true },
    { U'▒', medium_shade(), true },
    { U'▓', ~light_shade(), true },
    { U'│', columns(1, 3), true },
    { U'─', rows(3, 5), true },
    { U'┼', columns(1, 3) | rows(3, 5), true },
    { U'┌', painted(1, 0, 3, 4) | painted(1, 3, 4, 5), true },
    { U'┐', painted(1, 0, 3, 4) | painted(0, 3, 3, 5), true },
    { U'└', painted(1, 3, 3, 8) | painted(1, 3, 4, 5), true },
    { U'┘', painted(1, 3, 3, 8) | painted(0, 3, 3, 5), true },
    { U'├', columns(1, 3) | painted(1, 3, 4, 5), true },
    { U'┤', columns(1, 3) | painted(0, 3, 3, 5), true },
    { U'┬', rows(3, 5) | painted(1, 3, 3, 8), true },
    { U'┴', rows(3, 5) | painted(1, 0, 3, 5), true },
    { U'▪', painted(1, 3, 3, 6), false },
} };

struct Sample {
  double red, green, blue, alpha;
};

// Averages the source pixels in one sub-pixel's footprint. A source region
// larger than one pixel is box-filtered instead of point-sampled, which keeps
// a downscaled photo from aliasing; a region inside one pixel stays that
// pixel. The RGB average is premultiplied by alpha, so a transparent edge
// does not darken the colour it blends into.
Sample sample_region(Image const &image, double left, double top, double right, double bottom) {
  auto const width = image.get_width();
  auto const height = image.get_height();
  auto const x0 = std::clamp(int(std::floor(left)), 0, width - 1);
  auto const x1 = std::clamp(int(std::ceil(right)), x0 + 1, width);
  auto const y0 = std::clamp(int(std::floor(top)), 0, height - 1);
  auto const y1 = std::clamp(int(std::ceil(bottom)), y0 + 1, height);

  auto sum_red = 0.0;
  auto sum_green = 0.0;
  auto sum_blue = 0.0;
  auto sum_alpha = 0.0;
  auto count = 0;
  auto const *pixels = image.get_pixels().data();
  for (auto y = y0; y < y1; ++y) {
    auto const *pixel = pixels + (std::size_t(y) * width + x0) * 4;
    for (auto x = x0; x < x1; ++x, pixel += 4) {
      auto const alpha = double(pixel[3]);
      sum_red += pixel[0] * alpha;
      sum_green += pixel[1] * alpha;
      sum_blue += pixel[2] * alpha;
      sum_alpha += alpha;
      ++count;
    }
  }
  if (sum_alpha <= 0 or count == 0) {
    return { 0, 0, 0, 0 };
  }
  return { sum_red / sum_alpha, sum_green / sum_alpha, sum_blue / sum_alpha, sum_alpha / count };
}

// Squared colour distance with the eye's sensitivity folded in: green carries
// most of the perceived brightness, red more than blue.
double color_distance(Sample const &sample, std::array<double, 3> const &color) {
  auto const red = sample.red - color[0];
  auto const green = sample.green - color[1];
  auto const blue = sample.blue - color[2];
  return 2 * red * red + 4 * green * green + 3 * blue * blue;
}

uint8_t to_byte(double value) {
  return uint8_t(std::clamp(int(std::lround(value)), 0, 255));
}

}

std::vector<ImageCell> TextImageEncoder::encode(Image const &image, Rectangle const &dest, Rectangle const &clip, std::optional<Color> const &background, GlyphSet glyph_set) {
  if (dest.empty()) {
    return { };
  }
  auto const left = std::max(dest.x, clip.x);
  auto const top = std::max(dest.y, clip.y);
  auto const right = std::min(dest.right(), clip.right());
  auto const bottom = std::min(dest.bottom(), clip.bottom());
  if (left >= right or top >= bottom) {
    return { };
  }

  // One cell is one sample column wide and one sample row tall in the grid;
  // the source is sampled at each sub-pixel's centre, so an integer scale
  // reads each source pixel once.
  auto const grid_width = double(dest.width) * SAMPLE_COLUMNS;
  auto const grid_height = double(dest.height) * SAMPLE_ROWS;
  auto const source_width = image.get_width();
  auto const source_height = image.get_height();

  auto cells = std::vector<ImageCell> { };
  cells.reserve(std::size_t(right - left) * std::size_t(bottom - top));

  for (auto cy = top; cy < bottom; ++cy) {
    for (auto cx = left; cx < right; ++cx) {
      auto samples = std::array<Sample, SAMPLES> { };
      auto visible = false;
      for (auto sy = 0; sy < SAMPLE_ROWS; ++sy) {
        for (auto sx = 0; sx < SAMPLE_COLUMNS; ++sx) {
          auto const pixel_x = (cx - dest.x) * SAMPLE_COLUMNS + sx;
          auto const pixel_y = (cy - dest.y) * SAMPLE_ROWS + sy;
          auto const left = double(pixel_x) * source_width / grid_width;
          auto const right = double(pixel_x + 1) * source_width / grid_width;
          auto const top = double(pixel_y) * source_height / grid_height;
          auto const bottom = double(pixel_y + 1) * source_height / grid_height;
          auto sample = sample_region(image, left, top, right, bottom);
          if (sample.alpha > 0) {
            visible = true;
          }
          if (background) {
            auto const alpha = std::clamp(sample.alpha, 0.0, 255.0) / 255.0;
            sample.red = sample.red * alpha + background->red() * (1 - alpha);
            sample.green = sample.green * alpha + background->green() * (1 - alpha);
            sample.blue = sample.blue * alpha + background->blue() * (1 - alpha);
            sample.alpha = 255;
          }
          samples[sy * SAMPLE_COLUMNS + sx] = sample;
        }
      }
      if (not visible) {
        continue;
      }

      // The glyph and its two colours are chosen together: a candidate's
      // colours are the means of the samples under its ink and under its rest,
      // and the winner is the candidate those colours reproduce with the least
      // per-sample error -- drawn directly, or with the colours swapped so the
      // glyph paints its complement. Because the winning means are exact, they
      // reproduce the cell's average by construction.
      auto best_glyph = &GLYPHS[0];
      auto best_error = std::numeric_limits<double>::max();
      auto best_foreground = std::array<double, 3> { };
      auto best_background = std::array<double, 3> { };
      for (auto const &glyph : GLYPHS) {
        if (glyph_set == GlyphSet::SAFE and not glyph.safe) {
          continue;
        }

        auto ink_sum = std::array<double, 3> { };
        auto rest_sum = std::array<double, 3> { };
        for (auto i = 0; i < SAMPLES; ++i) {
          auto &sum = (glyph.ink >> i & 1) ? ink_sum : rest_sum;
          sum[0] += samples[i].red;
          sum[1] += samples[i].green;
          sum[2] += samples[i].blue;
        }
        auto const ink_count = int(std::popcount(glyph.ink));
        auto const rest_count = SAMPLES - ink_count;
        auto const overall = std::array<double, 3> {
          (ink_sum[0] + rest_sum[0]) / SAMPLES,
          (ink_sum[1] + rest_sum[1]) / SAMPLES,
          (ink_sum[2] + rest_sum[2]) / SAMPLES,
        };
        auto const ink_mean = std::array<double, 3> {
          ink_count > 0 ? ink_sum[0] / ink_count : overall[0],
          ink_count > 0 ? ink_sum[1] / ink_count : overall[1],
          ink_count > 0 ? ink_sum[2] / ink_count : overall[2],
        };
        auto const rest_mean = std::array<double, 3> {
          rest_count > 0 ? rest_sum[0] / rest_count : overall[0],
          rest_count > 0 ? rest_sum[1] / rest_count : overall[1],
          rest_count > 0 ? rest_sum[2] / rest_count : overall[2],
        };

        // The error of painting the ink with the ink mean and the rest with
        // the rest mean, and of the swapped assignment (the complement).
        auto direct_error = 0.0;
        auto inverse_error = 0.0;
        for (auto i = 0; i < SAMPLES; ++i) {
          auto const under_ink = (glyph.ink >> i & 1) != 0;
          direct_error += color_distance(samples[i], under_ink ? ink_mean : rest_mean);
          inverse_error += color_distance(samples[i], under_ink ? rest_mean : ink_mean);
        }
        if (direct_error < best_error) {
          best_error = direct_error;
          best_glyph = &glyph;
          best_foreground = ink_mean;
          best_background = rest_mean;
        }
        if (inverse_error < best_error) {
          best_error = inverse_error;
          best_glyph = &glyph;
          best_foreground = rest_mean;
          best_background = ink_mean;
        }
        if (best_error == 0) {
          break;
        }
      }

      cells.push_back(ImageCell {
          cx, cy, Char { best_glyph->code },
          Color { to_byte(best_foreground[0]), to_byte(best_foreground[1]), to_byte(best_foreground[2]) },
          Color { to_byte(best_background[0]), to_byte(best_background[1]), to_byte(best_background[2]) } });
    }
  }
  return cells;
}

}
