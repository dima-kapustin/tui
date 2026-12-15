#include <tui++/graph/EdgeRouter.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

bool orthogonal(std::vector<Point> const &points) {
  if (points.size() < 2) {
    return false;
  }
  for (auto i = std::size_t { 1 }; i < points.size(); ++i) {
    if (points[i - 1].x != points[i].x and points[i - 1].y != points[i].y) {
      return false;
    }
  }
  return true;
}

}

void test_EdgeRouter() {
  std::fprintf(stderr, "test_EdgeRouter: orthogonal A*\n");
  auto const blocked = std::vector<Rectangle> { Rectangle { 4, 0, 2, 6 } };
  auto router = graph::EdgeRouter(10, 10, blocked);
  auto route = router.route({ 1, 3 }, { 8, 3 });
  CHECK(not route.empty());
  CHECK(orthogonal(route));
  CHECK((route.front() == Point { 1, 3 }));
  CHECK((route.back() == Point { 8, 3 }));
  for (auto const &point : route) {
    CHECK(not router.is_blocked(point));
  }
  CHECK(route.size() >= 4);

  // The obstacle at the start or end is rejected.
  CHECK(router.route({ 4, 1 }, { 8, 3 }).empty());
  CHECK(router.route({ 1, 3 }, { 20, 3 }).empty());

  // A fresh router computes the same route deterministically.
  auto fresh = graph::EdgeRouter(10, 10, blocked);
  auto again = fresh.route({ 1, 3 }, { 8, 3 });
  CHECK(route == again);

  auto straight = graph::EdgeRouter(6, 4, { });
  auto line = straight.route({ 0, 1 }, { 5, 1 });
  CHECK((line.size() == 2));
  CHECK(orthogonal(line));

  // Forced start and end directions: leave east and arrive from the north.
  auto constrained = graph::EdgeRouter(10, 10, { });
  auto curved = constrained.route({ 1, 1 }, { 5, 5 }, 1, 2);
  CHECK(orthogonal(curved));
  CHECK((curved.front() == Point { 1, 1 }));
  CHECK((curved.back() == Point { 5, 5 }));
  CHECK(curved.size() >= 3);
  CHECK((curved[1].x > curved[0].x and curved[1].y == curved[0].y));
  CHECK((curved.back().y > curved[curved.size() - 2].y and curved.back().x == curved[curved.size() - 2].x));
}
