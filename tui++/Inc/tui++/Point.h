#pragma once

namespace tui {

struct Point {
  int x, y;

  constexpr bool operator==(Point const &other) const {
    return this->x == other.x and this->y == other.y;
  }
};

struct PointF {
  double x = 0.0;
  double y = 0.0;
};

}
