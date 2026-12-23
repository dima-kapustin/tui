#include <tui++/effects/Order.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tui::effects {

namespace {

std::uint64_t mix_hash(std::uint64_t value) {
  value += 0x9e3779b97f4a7c15ULL;
  value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
  value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
  return value ^ (value >> 31);
}

double left_to_right(int column, int columns) {
  return columns > 1 ? double(column) / double(columns - 1) : 0.0;
}

double right_to_left(int column, int columns) {
  return columns > 1 ? double(columns - 1 - column) / double(columns - 1) : 0.0;
}

double top_to_bottom(int row, int rows) {
  return rows > 1 ? double(row) / double(rows - 1) : 0.0;
}

double bottom_to_top(int row, int rows) {
  return rows > 1 ? double(rows - 1 - row) / double(rows - 1) : 0.0;
}

double center_out(int column, int row, int columns, int rows) {
  auto const half_columns = double(columns - 1) / 2.0;
  auto const half_rows = double(rows - 1) / 2.0;
  auto const dx = half_columns > 0.0 ? std::abs(double(column) - half_columns) / half_columns : 0.0;
  auto const dy = half_rows > 0.0 ? std::abs(double(row) - half_rows) / half_rows : 0.0;
  return std::sqrt((dx * dx + dy * dy) / 2.0);
}

}

double order_rank(Order order, int column, int row, int columns, int rows, std::uint64_t seed) {
  auto const x = left_to_right(column, columns);
  auto const xr = right_to_left(column, columns);
  auto const y = top_to_bottom(row, rows);
  auto const yr = bottom_to_top(row, rows);
  switch (order) {
  case Order::LEFT_TO_RIGHT:
    return x;
  case Order::RIGHT_TO_LEFT:
    return xr;
  case Order::TOP_TO_BOTTOM:
    return y;
  case Order::BOTTOM_TO_TOP:
    return yr;
  case Order::DIAGONAL_TOP_LEFT:
    return (x + y) / 2.0;
  case Order::DIAGONAL_TOP_RIGHT:
    return (xr + y) / 2.0;
  case Order::DIAGONAL_BOTTOM_LEFT:
    return (x + yr) / 2.0;
  case Order::DIAGONAL_BOTTOM_RIGHT:
    return (xr + yr) / 2.0;
  case Order::CENTER_OUT:
    return center_out(column, row, columns, rows);
  case Order::CENTER_IN:
    return 1.0 - center_out(column, row, columns, rows);
  case Order::RANDOM:
    return cell_noise(column, row, 0, seed);
  }
  return x;
}

double cell_noise(int column, int row, std::uint64_t frame, std::uint64_t seed) {
  auto const cell = std::uint64_t(std::uint32_t(column)) ^ (std::uint64_t(std::uint32_t(row)) << 32);
  auto const hash = mix_hash(mix_hash(seed ^ cell) ^ frame);
  return double(hash >> 11) * (1.0 / 9007199254740992.0);
}

}
