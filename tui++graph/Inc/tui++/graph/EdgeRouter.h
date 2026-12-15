#pragma once

#include <tui++/Point.h>
#include <tui++/Rectangle.h>

#include <vector>

namespace tui::graph {

// Routes orthogonal edges on a cell grid. Node boxes are blocked; the router
// leaves a soft usage cost on cells it has already used so later edges spread
// into free lanes where they can.
class EdgeRouter {
public:
  EdgeRouter(int width, int height, std::vector<Rectangle> const &blocked);

  // Cell coordinates; empty when the endpoints are outside the grid, blocked
  // or no path exists. `start_direction` (0 north, 1 east, 2 south, 3 west,
  // -1 any) forces the first step, and `end_direction` forces the direction
  // of the last step into `to`.
  std::vector<Point> route(Point from, Point to, int start_direction = -1, int end_direction = -1);

  bool is_blocked(Point point) const;
  bool contains(Point point) const;

private:
  int width;
  int height;
  std::vector<bool> blocked;
  std::vector<int> usage;

  int index(Point point) const;
};

}
