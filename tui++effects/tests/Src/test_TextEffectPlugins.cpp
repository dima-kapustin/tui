// Exercises the TTE-style effect registry: every plugin handles its own name,
// declines a non-TextEffectView target, survives every frame from 0 to 1, and
// leaves the final grid in place at progress 1 and on finish(false).
#include <tui++/Panel.h>
#include <tui++/effects/Plugins.h>
#include <tui++/effects/TextEffectView.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <string_view>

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
  CellGrid grid { 20, 8 };
  auto const red = Color { 255, 60, 20 };
  auto const blue = Color { 10, 20, 100 };
  auto const green = Color { 20, 220, 120 };
  auto const navy = Color { 8, 12, 30 };
  grid.set_text(1, 1, "TUI++EFFECTS", red, navy, Attributes { Attribute::BOLD });
  grid.set_text(2, 3, "fadewipesweep", green);
  grid.set_text(3, 5, "0123456789", blue, Color { 40, 30, 60 });
  grid.at(14, 2).background = Color { 50, 50, 80 };
  grid.at(15, 4).glyph = Char { '*' };
  grid.at(15, 4).attributes = Attributes { Attribute::ITALIC };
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

void check_grid_shape(CellGrid const &grid, CellGrid const &final_grid) {
  CHECK(grid.get_columns() == final_grid.get_columns());
  CHECK(grid.get_rows() == final_grid.get_rows());
}

bool has_content(CellGrid const &grid) {
  for (auto row = 0; row < grid.get_rows(); ++row) {
    for (auto column = 0; column < grid.get_columns(); ++column) {
      if (not grid.at(column, row).is_empty()) {
        return true;
      }
    }
  }
  return false;
}


EffectRequest make_request(std::string_view effect, std::shared_ptr<Component> target, Order order) {
  auto request = EffectRequest { };
  request.effect = std::string(effect);
  request.targets.push_back(std::move(target));
  request.settings = CellEffectOptions { order, 42 };
  return request;
}

}

void test_TextEffectPlugins() {
  std::fprintf(stderr, "test_TextEffectPlugins: registry names, frames, settle and finish\n");
  static auto const EXPECTED = std::array<std::string_view, 37> {
    "beams", "binarypath", "blackhole", "bouncyballs", "bubbles", "burn", "colorshift",
    "crumble", "decrypt", "errorcorrect", "expand", "fireworks", "highlight", "laseretch",
    "matrix", "middleout", "orbittingvolley", "overflow", "pour", "print", "rain",
    "randomsequence", "rings", "scattered", "slice", "slide", "smoke", "spotlights",
    "spray", "swarm", "sweep", "synthgrid", "thunderstorm", "unstable", "vhstape",
    "waves", "wipe",
  };

  auto const names = text_effect_names();
  CHECK(names.size() == EXPECTED.size());
  for (auto const name : EXPECTED) {
    CHECK(std::find(names.begin(), names.end(), name) != names.end());
  }
  auto const unique = std::set<std::string_view>(names.begin(), names.end());
  CHECK(unique.size() == names.size());

  auto const plugins = create_text_effect_plugins();
  CHECK(plugins.size() == names.size());
  auto const samples = std::array { 0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 1.0 };
  for (auto index = std::size_t { 0 }; index < names.size(); ++index) {
    auto const name = names[index];
    auto const &plugin = plugins[index];
    CHECK(plugin);
    CHECK(plugin->handles(name));
    CHECK(not plugin->handles("not-an-effect"));

    auto const final_grid = make_grid();
    CHECK(not plugin->create(make_request(name, make_component<Panel>(), Order::LEFT_TO_RIGHT)));

    auto view = make_component<TextEffectView>();
    view->set_grid(final_grid);
    auto effect = plugin->create(make_request(name, view, Order::LEFT_TO_RIGHT));
    CHECK(effect);
    for (auto const sample : samples) {
      effect->apply(sample);
      check_grid_shape(view->get_grid(), final_grid);
      if (sample == 0.25 or sample == 0.5 or sample == 0.75) {
        CHECK(has_content(view->get_grid()));
      }
    }
    CHECK(same_grid(view->get_grid(), final_grid));
    effect->finish(false);
    CHECK(same_grid(view->get_grid(), final_grid));

    // Cancelling mid-effect restores the grid the view showed when the
    // effect started.
    auto cancelled_view = make_component<TextEffectView>();
    cancelled_view->set_grid(final_grid);
    auto cancelled = plugin->create(make_request(name, cancelled_view, Order::RANDOM));
    CHECK(cancelled);
    cancelled->apply(0.5);
    check_grid_shape(cancelled_view->get_grid(), final_grid);
    cancelled->finish(false);
    CHECK(same_grid(cancelled_view->get_grid(), final_grid));
  }
}
