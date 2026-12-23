#pragma once

#include <cstdint>

namespace tui::effects {

// The direction cells enter an effect in: ranks grow from the named edge or
// diagonal, from the centre outwards, or in a shuffled order.
enum class Order {
  LEFT_TO_RIGHT,
  RIGHT_TO_LEFT,
  TOP_TO_BOTTOM,
  BOTTOM_TO_TOP,
  DIAGONAL_TOP_LEFT,
  DIAGONAL_TOP_RIGHT,
  DIAGONAL_BOTTOM_LEFT,
  DIAGONAL_BOTTOM_RIGHT,
  CENTER_OUT,
  CENTER_IN,
  RANDOM,
};

// The normalized rank 0..1 of cell (column, row) in a columns x rows grid for
// `order`: 0 is the first cell the effect reaches, 1 the last. A 1-cell axis
// collapses to 0 on that axis; `seed` makes RANDOM repeatable.
double order_rank(Order order, int column, int row, int columns, int rows, std::uint64_t seed = 0);

// A deterministic value in [0, 1) for one cell and frame: different frames or
// seeds give independent values. Effects that scramble cells use it.
double cell_noise(int column, int row, std::uint64_t frame = 0, std::uint64_t seed = 0);

}
