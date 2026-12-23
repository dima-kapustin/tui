// Exercises the decrypt effect: the typing phase shows the ramp and cipher
// cells, the decrypt phase scrambles deterministically and settles cells back
// to their final glyph, and finish restores the final grid.
#include <tui++/Panel.h>
#include <tui++/effects/Plugins.h>
#include <tui++/effects/TextEffectView.h>

#include <algorithm>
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

CellGrid make_grid() {
  CellGrid grid { 8, 1 };
  grid.set_text(0, 0, "ABCDEFGH", RED);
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

bool is_cipher_glyph(DecryptOptions const &options, Char glyph) {
  return std::find(options.cipher_symbols.begin(), options.cipher_symbols.end(), glyph) != options.cipher_symbols.end();
}

bool is_cipher_color(DecryptOptions const &options, std::optional<Color> const &color) {
  return color and std::find(options.cipher_colors.begin(), options.cipher_colors.end(), *color) != options.cipher_colors.end();
}

}

void test_Decrypt() {
  std::fprintf(stderr, "test_Decrypt: typing, deterministic scrambling and finish\n");

  auto const plugin = create_decrypt_plugin();
  CHECK(plugin->handles("decrypt"));
  CHECK(not plugin->handles("sweep"));
  CHECK(not plugin->create([] {
    EffectRequest request;
    request.effect = "decrypt";
    request.targets.push_back(make_component<Panel>());
    return request;
  }()));

  auto view = make_component<TextEffectView>();
  view->set_grid(make_grid());
  auto const final_grid = view->get_grid();
  auto const options = DecryptOptions { };

  EffectRequest request;
  request.effect = "decrypt";
  request.targets.push_back(view);
  request.settings = options;
  auto effect = plugin->create(request);
  CHECK(effect);

  effect->apply(0.0);
  for (auto column = 0; column < 8; ++column) {
    CHECK(view->get_grid().at(column, 0).is_empty());
  }

  effect->apply(1.0);
  CHECK(same_grid(view->get_grid(), final_grid));

  // Typing phase: the first cell is already a cipher cell, the second is on
  // the typing ramp's third symbol, and the fourth is still hidden.
  effect->apply(0.1);
  auto const &first = view->get_grid().at(0, 0);
  CHECK(is_cipher_glyph(options, first.glyph));
  CHECK(is_cipher_color(options, first.foreground));
  CHECK(view->get_grid().at(1, 0).glyph.get_code() == 0x2592);
  CHECK(is_cipher_color(options, view->get_grid().at(1, 0).foreground));
  CHECK(view->get_grid().at(3, 0).is_empty());

  // Decrypt phase: settled cells show their final glyph, unsettled cells stay
  // cipher cells, and the same progress draws the same frame.
  effect->apply(0.5);
  CHECK((view->get_grid().at(0, 0) == final_grid.at(0, 0)));
  CHECK((view->get_grid().at(1, 0) == final_grid.at(1, 0)));
  CHECK(is_cipher_glyph(options, view->get_grid().at(2, 0).glyph));
  CHECK(is_cipher_color(options, view->get_grid().at(2, 0).foreground));

  effect->apply(0.7);
  CHECK((view->get_grid().at(3, 0) == final_grid.at(3, 0)));
  CHECK(is_cipher_glyph(options, view->get_grid().at(4, 0).glyph));
  CHECK(is_cipher_color(options, view->get_grid().at(7, 0).foreground));
  auto const frame = view->get_grid().at(7, 0);
  effect->apply(0.7);
  CHECK((view->get_grid().at(7, 0) == frame));

  // Cancelling restores the final grid.
  effect->finish(false);
  CHECK(same_grid(view->get_grid(), final_grid));

  // Without cipher colors unsettled cells keep the final foreground while
  // the glyph still scrambles.
  auto plain = make_component<TextEffectView>();
  plain->set_grid(make_grid());
  auto plain_options = options;
  plain_options.cipher_colors.clear();
  EffectRequest plain_request;
  plain_request.effect = "decrypt";
  plain_request.targets.push_back(plain);
  plain_request.settings = plain_options;
  auto plain_effect = plugin->create(plain_request);
  CHECK(plain_effect);
  plain_effect->apply(0.7);
  CHECK(is_cipher_glyph(plain_options, plain->get_grid().at(7, 0).glyph));
  CHECK((plain->get_grid().at(7, 0).foreground == RED));
  plain_effect->finish(true);
  CHECK(same_grid(plain->get_grid(), final_grid));
}
