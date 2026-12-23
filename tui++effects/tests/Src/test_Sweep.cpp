// Exercises the sweep effect: the first half reveals the text in the reveal
// color, the second half recolors the cells to their final foreground in its
// own order.
#include <tui++/effects/Plugins.h>
#include <tui++/effects/TextEffectView.h>

#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;
using namespace tui::effects;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

Color const RED { 255, 60, 20 };
Color const REVEAL { 120, 130, 140 };

CellGrid make_grid() {
  CellGrid grid { 4, 1 };
  grid.set_text(0, 0, "ABCD", RED);
  return grid;
}

bool same_grid(CellGrid const &left, CellGrid const &right) {
  if (left.get_columns() != right.get_columns() or left.get_rows() != right.get_rows()) {
    return false;
  }
  for (auto row = 0; row < left.get_rows(); ++row) {
    for (auto column = 0; column < left.get_columns(); ++column) {
      if (not(left.at(column, row) == right.at(column, row))) {
        return false;
      }
    }
  }
  return true;
}

}

void test_Sweep() {
  std::fprintf(stderr, "test_Sweep: reveal pass, recolor pass and finish\n");

  auto const plugin = create_sweep_plugin();
  CHECK(plugin->handles("sweep"));
  CHECK(not plugin->handles("wipe"));

  auto view = make_component<TextEffectView>();
  view->set_grid(make_grid());
  auto const final_grid = view->get_grid();

  auto options = SweepOptions { };
  options.first_order = Order::LEFT_TO_RIGHT;
  options.second_order = Order::RIGHT_TO_LEFT;
  options.edge = 0.25;
  options.reveal_color = REVEAL;

  EffectRequest request;
  request.effect = "sweep";
  request.targets.push_back(view);
  request.settings = options;
  auto effect = plugin->create(request);
  CHECK(effect);

  effect->apply(0.0);
  for (auto column = 0; column < 4; ++column) {
    CHECK(view->get_grid().at(column, 0).is_empty());
  }

  // First half, halfway: the left two cells are revealed in the reveal color,
  // the rest are still hidden.
  effect->apply(0.25);
  for (auto column = 0; column < 2; ++column) {
    auto const &cell = view->get_grid().at(column, 0);
    CHECK((cell.glyph == final_grid.at(column, 0).glyph));
    CHECK((cell.foreground == REVEAL));
  }
  CHECK(view->get_grid().at(2, 0).is_empty());
  CHECK(view->get_grid().at(3, 0).is_empty());

  // At the midpoint all cells are revealed and still in the reveal color.
  effect->apply(0.5);
  for (auto column = 0; column < 4; ++column) {
    auto const &cell = view->get_grid().at(column, 0);
    CHECK((cell.glyph == final_grid.at(column, 0).glyph));
    CHECK((cell.foreground == REVEAL));
  }

  // Second half: RIGHT_TO_LEFT colors the right cells back first.
  effect->apply(0.75);
  CHECK((view->get_grid().at(3, 0).foreground == RED));
  CHECK((view->get_grid().at(2, 0).foreground == RED));
  CHECK((view->get_grid().at(1, 0).foreground == REVEAL));
  CHECK((view->get_grid().at(0, 0).foreground == REVEAL));

  effect->apply(1.0);
  CHECK(same_grid(view->get_grid(), final_grid));

  // Cancelling mid-effect settles on the final grid.
  effect->apply(0.25);
  effect->finish(false);
  CHECK(same_grid(view->get_grid(), final_grid));
}
