#include <tui++/graph/GraphNavigation.h>

#include <limits>

namespace tui {

std::optional<std::size_t> nearest_box_in_direction(
    std::vector<Rectangle> const &boxes, std::size_t from, GraphDirection direction) {
  if (from >= boxes.size()) {
    return std::nullopt;
  }
  auto const origin = boxes[from];
  auto const ox = origin.x + origin.width / 2;
  auto const oy = origin.y + origin.height / 2;
  auto best = std::optional<std::size_t> { };
  auto best_score = std::numeric_limits<long long>::max();
  for (auto i = std::size_t { 0 }; i < boxes.size(); ++i) {
    if (i == from) {
      continue;
    }
    auto const &box = boxes[i];
    long long const dx = static_cast<long long>(box.x + box.width / 2) - ox;
    long long const dy = static_cast<long long>(box.y + box.height / 2) - oy;
    auto forward = false;
    switch (direction) {
      case GraphDirection::LEFT:
        forward = dx < 0;
        break;
      case GraphDirection::RIGHT:
        forward = dx > 0;
        break;
      case GraphDirection::UP:
        forward = dy < 0;
        break;
      case GraphDirection::DOWN:
        forward = dy > 0;
        break;
    }
    if (not forward) {
      continue;
    }
    auto const score = dx * dx + dy * dy;
    if (not best or score < best_score) {
      best = i;
      best_score = score;
    }
  }
  return best;
}

std::optional<std::size_t> first_box_in_reading_order(
    std::vector<Rectangle> const &boxes, bool reverse) {
  auto best = std::optional<std::size_t> { };
  for (auto i = std::size_t { 0 }; i < boxes.size(); ++i) {
    if (not best) {
      best = i;
      continue;
    }
    auto const &box = boxes[i];
    auto const &current = boxes[*best];
    auto const before = box.y < current.y or (box.y == current.y and box.x < current.x);
    auto const after = box.y > current.y or (box.y == current.y and box.x > current.x);
    if (reverse ? after : before) {
      best = i;
    }
  }
  return best;
}

}
