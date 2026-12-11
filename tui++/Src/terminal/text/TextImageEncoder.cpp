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

struct Error {
  double red, green, blue;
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

double luminance(Sample const &sample) {
  return 0.299 * sample.red + 0.587 * sample.green + 0.114 * sample.blue;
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

  // A cell's two colours and ink mask cannot reproduce its 32 samples
  // exactly. The residual is diffused to the cells to the right and below
  // (Floyd-Steinberg weights), which keeps a smooth gradient from banding.
  auto const cell_columns = right - left;
  auto const cell_rows = bottom - top;
  auto errors = std::vector<Error>(std::size_t(cell_columns) * cell_rows);
  auto error_at = [&](int x, int y) -> Error& {
    return errors[std::size_t(y) * cell_columns + x];
  };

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

      // The error this cell inherited from its already-processed neighbours.
      auto const error_x = cx - left;
      auto const error_y = cy - top;
      auto const diffused = error_at(error_x, error_y);

      auto lumas = std::array<double, SAMPLES> { };
      auto total_luminance = 0.0;
      for (auto i = 0; i < SAMPLES; ++i) {
        lumas[i] = luminance(samples[i]);
        total_luminance += lumas[i];
      }
      auto const threshold = total_luminance / SAMPLES;

      auto mask = uint32_t { 0 };
      auto foreground = std::array<double, 3> { };
      auto background_sum = std::array<double, 3> { };
      auto foreground_count = 0;
      auto background_count = 0;
      for (auto i = 0; i < SAMPLES; ++i) {
        auto const &sample = samples[i];
        if (lumas[i] < threshold) {
          mask |= uint32_t { 1 } << i;
          foreground[0] += sample.red;
          foreground[1] += sample.green;
          foreground[2] += sample.blue;
          ++foreground_count;
        } else {
          background_sum[0] += sample.red;
          background_sum[1] += sample.green;
          background_sum[2] += sample.blue;
          ++background_count;
        }
      }
      // The average the cell's samples actually have, before the glyph's two
      // colours and ink mask approximate it.
      auto const source_average = std::array<double, 3> {
        (foreground[0] + background_sum[0]) / SAMPLES,
        (foreground[1] + background_sum[1]) / SAMPLES,
        (foreground[2] + background_sum[2]) / SAMPLES,
      };

      if (foreground_count == 0) {
        foreground = background_sum;
        foreground_count = background_count;
      } else if (background_count == 0) {
        background_sum = foreground;
        background_count = foreground_count;
      }

      auto best_glyph = &GLYPHS[0];
      auto best_distance = std::numeric_limits<int>::max();
      auto inverse = false;
      for (auto const &glyph : GLYPHS) {
        if (glyph_set == GlyphSet::SAFE and not glyph.safe) {
          continue;
        }
        auto const distance = std::popcount(mask ^ glyph.ink);
        if (distance < best_distance) {
          best_distance = distance;
          best_glyph = &glyph;
          inverse = false;
          if (distance == 0) {
            break;
          }
        }
        // The font draws the glyph's own ink; matching its complement and
        // swapping the colors is the same picture with the other face.
        auto const inverted = std::popcount(mask ^ ~glyph.ink);
        if (inverted < best_distance) {
          best_distance = inverted;
          best_glyph = &glyph;
          inverse = true;
          if (inverted == 0) {
            break;
          }
        }
      }

      // Apply the inherited error to both faces, then measure what the chosen
      // glyph will actually average and diffuse the remainder.
      auto const foreground_average = std::array<double, 3> {
        std::clamp(foreground[0] / foreground_count + diffused.red, 0.0, 255.0),
        std::clamp(foreground[1] / foreground_count + diffused.green, 0.0, 255.0),
        std::clamp(foreground[2] / foreground_count + diffused.blue, 0.0, 255.0),
      };
      auto const background_average = std::array<double, 3> {
        std::clamp(background_sum[0] / background_count + diffused.red, 0.0, 255.0),
        std::clamp(background_sum[1] / background_count + diffused.green, 0.0, 255.0),
        std::clamp(background_sum[2] / background_count + diffused.blue, 0.0, 255.0),
      };
      auto const ink = std::popcount(best_glyph->ink);
      auto const output_foreground = inverse ? background_average : foreground_average;
      auto const output_background = inverse ? foreground_average : background_average;
      auto const rendered = std::array<double, 3> {
        (output_foreground[0] * ink + output_background[0] * (SAMPLES - ink)) / SAMPLES,
        (output_foreground[1] * ink + output_background[1] * (SAMPLES - ink)) / SAMPLES,
        (output_foreground[2] * ink + output_background[2] * (SAMPLES - ink)) / SAMPLES,
      };
      auto const error = Error {
        source_average[0] - rendered[0],
        source_average[1] - rendered[1],
        source_average[2] - rendered[2],
      };
      auto add_error = [&](int x, int y, double factor) {
        if (x < 0 or x >= cell_columns or y < 0 or y >= cell_rows) {
          return;
        }
        auto &target = error_at(x, y);
        target.red += error.red * factor;
        target.green += error.green * factor;
        target.blue += error.blue * factor;
      };
      add_error(error_x + 1, error_y, 7.0 / 16.0);
      add_error(error_x - 1, error_y + 1, 3.0 / 16.0);
      add_error(error_x, error_y + 1, 5.0 / 16.0);
      add_error(error_x + 1, error_y + 1, 1.0 / 16.0);

      cells.push_back(ImageCell {
          cx, cy, Char { best_glyph->code },
          Color { to_byte(output_foreground[0]), to_byte(output_foreground[1]), to_byte(output_foreground[2]) },
          Color { to_byte(output_background[0]), to_byte(output_background[1]), to_byte(output_background[2]) } });
    }
  }
  return cells;
}

}
