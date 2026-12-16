#pragma once

#include <tui++/Rectangle.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace tui {

enum class GraphDirection {
  LEFT,
  RIGHT,
  UP,
  DOWN,
};

// The box nearest `from` in `direction`, measured between box centres. A
// candidate must lie strictly past `from` along the direction axis; ties keep
// the lower box index.
std::optional<std::size_t> nearest_box_in_direction(
    std::vector<Rectangle> const &boxes, std::size_t from, GraphDirection direction);

// The first or last box in visual reading order: top to bottom, then left to
// right, ties by box index.
std::optional<std::size_t> first_box_in_reading_order(
    std::vector<Rectangle> const &boxes, bool reverse = false);

}
