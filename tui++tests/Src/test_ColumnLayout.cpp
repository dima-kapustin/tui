// Exercises ColumnLayout: the vertical stack, the preferred size it reports
// and the horizontal placement of a narrow child between two filling ones.
#include <tui++/ColumnLayout.h>
#include <tui++/Panel.h>
#include <tui++/terminal/Terminal.h>

#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

void test_ColumnLayout() {
  terminal.set_type("text");

  auto host = make_component<Panel>();
  host->set_layout(std::make_shared<ColumnLayout>(2));
  host->set_size({ 20, 20 });

  // A filling row, a narrow fixed row (centred) and a second filling row.
  auto wide = make_component<Panel>();
  wide->set_preferred_size(Dimension { 10, 1 });
  auto narrow = make_component<Panel>();
  narrow->set_preferred_size(Dimension { 4, 1 });
  narrow->set_maximum_size(Dimension { 4, 1 });
  auto last = make_component<Panel>();
  last->set_preferred_size(Dimension { 30, 2 });
  host->add(wide);
  host->add(narrow);
  host->add(last);

  // The preferred width is the widest child; the height is the rows plus the
  // two gaps.
  CHECK(host->get_preferred_size().width == 30);
  CHECK(host->get_preferred_size().height == 1 + 1 + 2 + 2 * 2);

  host->invalidate();
  host->validate();

  auto check = [](std::shared_ptr<Component> const &c, Rectangle const &expected) {
    auto b = c->get_bounds();
    CHECK(b.x == expected.x and b.y == expected.y and b.width == expected.width and b.height == expected.height);
  };
  check(wide, Rectangle { 0, 0, 20, 1 });
  check(narrow, Rectangle { 8, 3, 4, 1 });
  check(last, Rectangle { 0, 6, 20, 2 });
}
