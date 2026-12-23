// Exercises the wipe effect: hidden at the start, the ramp boundary at the
// sweep front, final content at the end, order reversal and cancellation.
#include <tui++/Panel.h>
#include <tui++/effects/Plugins.h>
#include <tui++/effects/TextEffectView.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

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

CellGrid make_grid() {
  CellGrid grid { 4, 2 };
  auto const red = Color { 255, 60, 20 };
  auto const blue = Color { 10, 20, 100 };
  grid.set_text(0, 0, "ABCD", red, blue);
  grid.set_text(0, 1, "EFGH", red, blue);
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

std::shared_ptr<TextEffectView> make_view() {
  auto view = make_component<TextEffectView>();
  view->set_grid(make_grid());
  return view;
}

EffectRequest make_request(std::shared_ptr<Component> const &target) {
  EffectRequest request;
  request.effect = "wipe";
  request.targets.push_back(target);
  return request;
}

void check_all_empty(CellGrid const &grid) {
  for (auto row = 0; row < grid.get_rows(); ++row) {
    for (auto column = 0; column < grid.get_columns(); ++column) {
      CHECK(grid.at(column, row).is_empty());
    }
  }
}

}

void test_Wipe() {
  std::fprintf(stderr, "test_Wipe: boundary ramp, reveal order and finish\n");

  auto const plugin = create_wipe_plugin();
  CHECK(plugin->handles("wipe"));
  CHECK(not plugin->handles("sweep"));
  CHECK(not plugin->handles("decrypt"));

  // The plugin declines a target that is not a TextEffectView.
  CHECK(not plugin->create(make_request(make_component<Panel>())));

  auto view = make_view();
  auto const final_grid = view->get_grid();
  auto effect = plugin->create(make_request(view));
  CHECK(effect);

  effect->apply(0.0);
  check_all_empty(view->get_grid());

  effect->apply(1.0);
  CHECK(same_grid(view->get_grid(), final_grid));

  // At 0.65 the first two columns are final, the third is the sweep front
  // (the shades ramp's third symbol) and the fourth has not been reached.
  effect->apply(0.65);
  for (auto row = 0; row < 2; ++row) {
    CHECK((view->get_grid().at(0, row) == final_grid.at(0, row)));
    CHECK((view->get_grid().at(1, row) == final_grid.at(1, row)));
    auto const &front = view->get_grid().at(2, row);
    CHECK(front.glyph.get_code() == 0x2592);
    CHECK((front.foreground == final_grid.at(2, row).foreground));
    CHECK((front.background == final_grid.at(2, row).background));
    CHECK(view->get_grid().at(3, row).is_empty());
  }

  // Cancelling restores the final grid.
  effect->finish(false);
  CHECK(same_grid(view->get_grid(), final_grid));

  // RIGHT_TO_LEFT reaches the right edge first.
  auto reversed = make_view();
  auto options = WipeOptions { };
  options.order = Order::RIGHT_TO_LEFT;
  auto request = make_request(reversed);
  request.settings = options;
  auto reversed_effect = plugin->create(request);
  CHECK(reversed_effect);
  reversed_effect->apply(0.5);
  for (auto row = 0; row < 2; ++row) {
    CHECK((reversed->get_grid().at(3, row) == final_grid.at(3, row)));
    CHECK((reversed->get_grid().at(2, row) == final_grid.at(2, row)));
    CHECK(reversed->get_grid().at(1, row).is_empty());
    CHECK(reversed->get_grid().at(0, row).is_empty());
  }
}
