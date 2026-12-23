#include "EffectKit.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace tui::effects::detail {

TextGridEffect::TextGridEffect(EffectRequest const &request) {
  for (auto const &target : request.targets) {
    if (auto view = std::dynamic_pointer_cast<TextEffectView>(target)) {
      auto final_grid = view->get_grid();
      this->targets.push_back(Target { std::move(view), std::move(final_grid) });
    }
  }
}

void TextGridEffect::finish(bool completed) {
  (void)completed;
  for (auto &target : this->targets) {
    target.view->get_grid() = target.final_grid;
  }
}

Color mix_color(Color const &from, Color const &to, double amount) {
  auto const t = clamp01(amount);
  auto mix = [t](uint8_t a, uint8_t b) {
    return uint8_t(std::lround(a * (1.0 - t) + b * t));
  };
  return Color { mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue()) };
}

Color adjust_brightness(Color const &color, double factor) {
  auto channel = [factor](uint8_t value) {
    return uint8_t(std::clamp(std::lround(double(value) * factor), 0L, 255L));
  };
  return Color { channel(color.red()), channel(color.green()), channel(color.blue()) };
}

Color gradient_color(std::vector<Color> const &stops, double t) {
  if (stops.empty()) {
    return Color { 255, 255, 255 };
  }
  if (stops.size() == 1) {
    return stops.front();
  }
  auto const scaled = clamp01(t) * double(stops.size() - 1);
  auto const index = std::min(stops.size() - 2, std::size_t(scaled));
  auto const fraction = scaled - double(index);
  return mix_color(stops[index], stops[index + 1], fraction);
}

Color hue_color(double hue) {
  auto const h = hue - std::floor(hue);
  auto const scaled = h * 6.0;
  auto const sector = int(scaled) % 6;
  auto const fraction = scaled - std::floor(scaled);
  auto const q = uint8_t(std::lround(255.0 * (1.0 - fraction)));
  auto const t = uint8_t(std::lround(255.0 * fraction));
  switch (sector) {
  case 0:
    return Color { 255, int(t), 0 };
  case 1:
    return Color { int(q), 255, 0 };
  case 2:
    return Color { 0, 255, int(t) };
  case 3:
    return Color { 0, int(q), 255 };
  case 4:
    return Color { int(t), 0, 255 };
  default:
    return Color { 255, 0, int(q) };
  }
}

double noise(int column, int row, std::uint64_t salt, std::uint64_t seed) {
  return cell_noise(column, row, salt, seed);
}

std::vector<GridCell> collect_cells(CellGrid const &grid) {
  auto cells = std::vector<GridCell> { };
  for (auto row = 0; row < grid.get_rows(); ++row) {
    for (auto column = 0; column < grid.get_columns(); ++column) {
      auto const &cell = grid.at(column, row);
      if (not cell.is_empty()) {
        cells.push_back(GridCell { column, row, cell });
      }
    }
  }
  return cells;
}

std::vector<std::size_t> shuffled_indices(std::size_t count, std::uint64_t seed) {
  auto indices = std::vector<std::size_t>(count);
  std::iota(indices.begin(), indices.end(), std::size_t { 0 });
  std::sort(indices.begin(), indices.end(), [seed](std::size_t left, std::size_t right) {
    auto const left_noise = cell_noise(int(left), 0, 31, seed);
    auto const right_noise = cell_noise(int(right), 0, 31, seed);
    return left_noise == right_noise ? left < right : left_noise < right_noise;
  });
  return indices;
}

void put_cell(CellGrid &grid, int column, int row, EffectCell const &cell) {
  if (column >= 0 and row >= 0 and column < grid.get_columns() and row < grid.get_rows()) {
    grid.at(column, row) = cell;
  }
}

void put_glyph(CellGrid &grid, int column, int row, Char glyph, std::optional<Color> foreground, std::optional<Color> background) {
  if (column >= 0 and row >= 0 and column < grid.get_columns() and row < grid.get_rows()) {
    auto &cell = grid.at(column, row);
    cell.glyph = glyph;
    cell.foreground = foreground;
    cell.background = background;
  }
}

void put_uniform(CellGrid &grid, CellGrid const &final_grid, Char glyph, Color const &color) {
  for (auto row = 0; row < final_grid.get_rows(); ++row) {
    for (auto column = 0; column < final_grid.get_columns(); ++column) {
      auto const &source = final_grid.at(column, row);
      if (source.is_empty()) {
        continue;
      }
      auto cell = source;
      cell.glyph = glyph;
      cell.foreground = color;
      put_cell(grid, column, row, cell);
    }
  }
}

}
