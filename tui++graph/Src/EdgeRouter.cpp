#include <tui++/graph/EdgeRouter.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <queue>
#include <tuple>
#include <vector>

namespace tui::graph {

namespace {

constexpr int STEP_COST = 10;
constexpr int TURN_COST = 25;
constexpr int REUSE_COST = 8;
constexpr int NO_DIRECTION = 4;

constexpr std::array<int, 4> DX = { 0, 1, 0, -1 };
constexpr std::array<int, 4> DY = { -1, 0, 1, 0 };

int direction_of(int dx, int dy) {
  if (dx > 0) {
    return 1;
  }
  if (dx < 0) {
    return 3;
  }
  if (dy > 0) {
    return 2;
  }
  return 0;
}

}

EdgeRouter::EdgeRouter(int width, int height, std::vector<Rectangle> const &blocked) :
    width(std::max(0, width)), height(std::max(0, height)),
    blocked(std::size_t(this->width) * std::size_t(this->height), false),
    usage(std::size_t(this->width) * std::size_t(this->height), 0) {
  for (auto const &rect : blocked) {
    for (auto y = std::max(0, rect.y); y < std::min(this->height, rect.bottom()); ++y) {
      for (auto x = std::max(0, rect.x); x < std::min(this->width, rect.right()); ++x) {
        this->blocked[std::size_t(y) * std::size_t(this->width) + std::size_t(x)] = true;
      }
    }
  }
}

int EdgeRouter::index(Point point) const {
  return point.y * this->width + point.x;
}

bool EdgeRouter::contains(Point point) const {
  return point.x >= 0 and point.y >= 0 and point.x < this->width and point.y < this->height;
}

bool EdgeRouter::is_blocked(Point point) const {
  return not contains(point) or this->blocked[std::size_t(index(point))];
}

std::vector<Point> EdgeRouter::route(Point from, Point to, int start_direction, int end_direction) {
  if (this->width <= 0 or this->height <= 0 or is_blocked(from) or is_blocked(to)) {
    return { };
  }
  auto const state_count = std::size_t(this->width) * std::size_t(this->height) * 5;
  auto const state_of = [&](Point point, int direction) {
    return (std::size_t(index(point)) * 5 + std::size_t(direction));
  };
  auto const cell_of = [&](std::size_t state) {
    auto const cell = state / 5;
    return Point { int(cell % std::size_t(this->width)), int(cell / std::size_t(this->width)) };
  };
  auto const direction_of_state = [](std::size_t state) {
    return int(state % 5);
  };

  auto const start = state_of(from, NO_DIRECTION);
  auto const heuristic = [&](Point point) {
    return (std::abs(point.x - to.x) + std::abs(point.y - to.y)) * STEP_COST;
  };

  auto const infinity = std::numeric_limits<int>::max() / 4;
  auto best = std::vector<int>(state_count, infinity);
  auto previous = std::vector<std::size_t>(state_count, state_count);
  struct Open {
    int f;
    int g;
    std::size_t state;
  };
  auto const worse = [](Open const &a, Open const &b) {
    if (a.f != b.f) {
      return a.f > b.f;
    }
    if (a.g != b.g) {
      return a.g > b.g;
    }
    return a.state > b.state;
  };
  auto open = std::priority_queue<Open, std::vector<Open>, decltype(worse)> { worse };
  best[start] = 0;
  open.push({ heuristic(from), 0, start });

  auto finish = std::size_t { state_count };
  while (not open.empty()) {
    auto const current = open.top();
    open.pop();
    if (current.g != best[current.state]) {
      continue;
    }
    auto const cell = cell_of(current.state);
    auto const direction = direction_of_state(current.state);
    if (cell == to and (end_direction < 0 or direction == end_direction)) {
      finish = current.state;
      break;
    }
    for (auto next_dir = 0; next_dir < 4; ++next_dir) {
      if (current.state == start and start_direction >= 0 and next_dir != start_direction) {
        continue;
      }
      if (direction != NO_DIRECTION and next_dir == (direction + 2) % 4) {
        continue;
      }
      auto const next = Point { cell.x + DX[std::size_t(next_dir)], cell.y + DY[std::size_t(next_dir)] };
      if (is_blocked(next)) {
        continue;
      }
      auto const next_state = state_of(next, next_dir);
      auto cost = STEP_COST;
      if (direction != NO_DIRECTION and next_dir != direction) {
        cost += TURN_COST;
      }
      auto const cell_index = std::size_t(index(next));
      cost += REUSE_COST * std::min(this->usage[cell_index], 4);
      auto const g = current.g + cost;
      if (g < best[next_state]) {
        best[next_state] = g;
        previous[next_state] = current.state;
        open.push({ g + heuristic(next), g, next_state });
      }
    }
  }

  if (finish == state_count) {
    return { };
  }

  auto cells = std::vector<Point> { };
  for (auto state = finish; state != state_count; state = previous[state]) {
    cells.push_back(cell_of(state));
    if (state == start) {
      break;
    }
  }
  std::reverse(cells.begin(), cells.end());

  auto simplified = std::vector<Point> { };
  if (not cells.empty()) {
    simplified.push_back(cells.front());
    for (auto i = std::size_t { 1 }; i + 1 < cells.size(); ++i) {
      auto const prev = cells[i - 1];
      auto const cur = cells[i];
      auto const next = cells[i + 1];
      auto const d1 = direction_of(cur.x - prev.x, cur.y - prev.y);
      auto const d2 = direction_of(next.x - cur.x, next.y - cur.y);
      if (d1 != d2) {
        simplified.push_back(cur);
      }
    }
    if (cells.size() > 1) {
      simplified.push_back(cells.back());
    }
  }

  for (auto i = std::size_t { 0 }; i + 1 < simplified.size(); ++i) {
    auto const a = simplified[i];
    auto const b = simplified[i + 1];
    auto const dx = (b.x > a.x) - (b.x < a.x);
    auto const dy = (b.y > a.y) - (b.y < a.y);
    auto const length = std::abs(b.x - a.x) + std::abs(b.y - a.y);
    for (auto step = 0; step <= length; ++step) {
      auto const cell = Point { a.x + dx * step, a.y + dy * step };
      if (contains(cell)) {
        ++this->usage[std::size_t(index(cell))];
      }
    }
  }
  return simplified;
}

}
