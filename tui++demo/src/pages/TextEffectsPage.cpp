// The text effects page: a TextEffectView holding gradient text over a
// patterned card. The effect, order and duration pickers fill an
// EffectRequest; Play runs it through EffectManager and the view is rewritten
// in place every frame.

#include "../DemoPage.h"
#include "../TextLine.h"
#include "Pages.h"

#if defined(TUI_DEMO_EFFECTS)

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CharIterator.h>
#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/FlowLayout.h>
#include <tui++/Graphics.h>
#include <tui++/OverlayLayout.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/effects/CellGrid.h>
#include <tui++/effects/EffectManager.h>
#include <tui++/effects/Order.h>
#include <tui++/effects/Plugins.h>
#include <tui++/effects/TextEffectView.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/util/utf-8.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

Color mix_color(Color const &from, Color const &to, double amount) {
  auto mix = [amount](uint8_t a, uint8_t b) {
    return uint8_t(std::lround(a * (1.0 - amount) + b * amount));
  };
  return Color { mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue()) };
}

// A cyan-to-magenta-to-amber sweep across the grid columns.
Color gradient_at(double t) {
  auto const cyan = Color { 0, 220, 255 };
  auto const magenta = Color { 220, 90, 255 };
  auto const amber = Color { 255, 170, 60 };
  t = std::clamp(t, 0.0, 1.0);
  return t < 0.5 ? mix_color(cyan, magenta, t * 2.0) : mix_color(magenta, amber, (t - 0.5) * 2.0);
}

effects::CellGrid make_grid(int columns, int rows) {
  effects::CellGrid grid { columns, rows };
  auto const lines = std::vector<std::pair<int, std::string>> {
    { std::max(0, rows / 2 - 2), "T U I + +   E F F E C T S" },
    { std::max(0, rows / 2 - 1), "all 37 TTE effects" },
    { std::max(0, rows / 2), "opacity, colour and noise" },
  };
  for (auto const &[row, line] : lines) {
    if (row >= rows) {
      continue;
    }
    auto column = std::max(0, (columns - int(util::glyph_width(line))) / 2);
    for (auto &&ch : to_chars(line)) {
      auto const glyph_width = std::max(1, ch.glyph_width());
      if (ch.get_code() != U' ' and column >= 0 and column < columns) {
        auto &cell = grid.at(column, row);
        cell.glyph = ch;
        cell.foreground = gradient_at(columns > 1 ? double(column) / double(columns - 1) : 0.0);
      }
      column += glyph_width;
    }
  }
  return grid;
}

std::string effect_label(std::string_view name) {
  static auto const LABELS = std::array<std::pair<std::string_view, std::string_view>, 37> { {
      { "beams", "Beams" },
      { "binarypath", "Binary path" },
      { "blackhole", "Black hole" },
      { "bouncyballs", "Bouncy balls" },
      { "bubbles", "Bubbles" },
      { "burn", "Burn" },
      { "colorshift", "Color shift" },
      { "crumble", "Crumble" },
      { "decrypt", "Decrypt" },
      { "errorcorrect", "Error correct" },
      { "expand", "Expand" },
      { "fireworks", "Fireworks" },
      { "highlight", "Highlight" },
      { "laseretch", "Laser etch" },
      { "matrix", "Matrix" },
      { "middleout", "Middle out" },
      { "orbittingvolley", "Orbitting volley" },
      { "overflow", "Overflow" },
      { "pour", "Pour" },
      { "print", "Print" },
      { "rain", "Rain" },
      { "randomsequence", "Random sequence" },
      { "rings", "Rings" },
      { "scattered", "Scattered" },
      { "slice", "Slice" },
      { "slide", "Slide" },
      { "smoke", "Smoke" },
      { "spotlights", "Spotlights" },
      { "spray", "Spray" },
      { "swarm", "Swarm" },
      { "sweep", "Sweep" },
      { "synthgrid", "Synth grid" },
      { "thunderstorm", "Thunderstorm" },
      { "unstable", "Unstable" },
      { "vhstape", "VHS tape" },
      { "waves", "Waves" },
      { "wipe", "Wipe" },
  } };
  for (auto const &[key, label] : LABELS) {
    if (key == name) {
      return std::string(label);
    }
  }
  return std::string(name);
}

// The card behind the grid: a dark face with a subtle checker pattern. Empty
// grid cells leave this pattern visible through the view.
class PatternPanel final: public Panel {
public:
  void paint(Graphics &g) override {
    auto metrics = screen.get_text_metrics();
    auto const cell_width = std::max(1, metrics ? metrics->get_char_width('M') : 1);
    auto const cell_height = std::max(1, metrics ? metrics->get_line_height() : 1);
    g.set_foreground_color(std::nullopt);
    g.set_background_color(Color { 22, 26, 38 });
    g.fill_rect(0, 0, get_width(), get_height());
    g.set_background_color(Color { 32, 38, 54 });
    for (auto y = 0; y < get_height(); y += cell_height) {
      for (auto x = 0; x < get_width(); x += cell_width) {
        if (((x / cell_width) + (y / cell_height)) % 2 == 0) {
          g.fill_rect(x, y, cell_width, cell_height);
        }
      }
    }
    // Component::paint paints the view child without refilling the face the
    // pattern was just drawn on.
    Component::paint(g);
  }
};

class TextEffectsPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Text effects";
  }

  std::vector<std::string> description() const override {
    return {
      "TTE-style cell effects on a TextEffectView: all 37 effects",
      "rewrite the grid each frame; pick an order and duration, then Play.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

  void deactivate() override {
    if (this->view) {
      effects::EffectManager::single->stop(this->view.get());
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto intro = make_component<TextLine>(std::vector<std::string> {
        "TextEffectView: 37 TTE-style cell effects over a grid of EffectCells",
        "The grid keeps the final text; each frame rewrites it, and empty cells show the card.",
    });
    add(intro, BorderLayout::NORTH);

    auto metrics = screen.get_text_metrics();
    auto const cell_width = std::max(1, metrics ? metrics->get_char_width('M') : 1);
    auto const cell_height = std::max(1, metrics ? metrics->get_line_height() : 1);
    auto const screen_columns = std::max(24, screen.get_size().width / cell_width);
    auto const screen_rows = std::max(10, screen.get_size().height / cell_height);
    auto const columns = std::clamp(screen_columns - 34, 20, 64);
    auto const rows = std::clamp(screen_rows - 12, 6, 12);
    auto const grid_size = Dimension { columns * cell_width, rows * cell_height };

    auto stage = make_component<Panel>();
    stage->set_layout(std::make_shared<OverlayLayout>(stage.get()));
    this->view = make_component<effects::TextEffectView>();
    this->view->set_grid(make_grid(columns, rows));
    this->view->set_minimum_size(grid_size);
    this->view->set_maximum_size(grid_size);
    auto card = make_component<PatternPanel>();
    card->set_preferred_size(grid_size);
    card->set_minimum_size(grid_size);
    card->set_maximum_size(grid_size);
    // The overlay paints the last child first: the view goes first so it
    // paints over the card.
    stage->add(this->view);
    stage->add(card);
    add(stage, BorderLayout::CENTER);

    auto controls = make_component<Panel>();
    controls->set_layout(std::make_shared<BoxLayout>(controls.get(), BoxLayout::Y));
    auto row = make_component<Panel>();
    row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 1, 0));

    auto const effect_names = effects::text_effect_names();
    auto labels = std::vector<std::string> { };
    labels.reserve(effect_names.size());
    for (auto const name : effect_names) {
      labels.push_back(effect_label(name));
    }
    auto effect_title = make_component<TextLine>(std::vector<std::string> { "Effect:" });
    this->effect = make_component<ComboBox>(labels);
    this->effect->set_selected_index(std::size_t { 0 });
    this->effect->set_maximum_row_count(12);
    auto order_label = make_component<TextLine>(std::vector<std::string> { "Order:" });
    this->order = make_component<ComboBox>(std::vector<std::string> { "Left to right", "Right to left", "Top to bottom", "Center out", "Random" });
    this->order->set_selected_index(std::size_t { 0 });
    auto duration_label = make_component<TextLine>(std::vector<std::string> { "Duration:" });
    this->duration = make_component<ComboBox>(std::vector<std::string> { "0.4 s", "0.8 s", "1.2 s", "1.6 s" });
    this->duration->set_selected_index(std::size_t { 1 });
    auto play = make_component<Button>("Play");

    row->add(effect_title);
    row->add(this->effect);
    row->add(order_label);
    row->add(this->order);
    row->add(duration_label);
    row->add(this->duration);
    row->add(play);
    controls->add(row);

    this->status = make_component<TextLine>(std::vector<std::string> { });
    controls->add(this->status);
    add(controls, BorderLayout::SOUTH);

    this->effect->add_listener([this](ActionEvent &) {
      update_status();
    });
    this->order->add_listener([this](ActionEvent &) {
      update_status();
    });
    this->duration->add_listener([this](ActionEvent &) {
      update_status();
    });
    play->add_listener([this](ActionEvent &) {
      play_effect();
    });
    update_status();
  }

private:
  std::string selected_text(std::shared_ptr<ComboBox> const &combo) const {
    return combo ? combo->get_selected_item() : std::string { };
  }

  void update_status() {
    if (not this->status) {
      return;
    }
    this->status->set_text(selected_text(this->effect) + " - " + selected_text(this->order) + " - " + selected_text(this->duration) + " (click Play)");
  }

  void play_effect() {
    if (not this->view) {
      return;
    }
    constexpr auto ORDERS = std::array {
        effects::Order::LEFT_TO_RIGHT,
        effects::Order::RIGHT_TO_LEFT,
        effects::Order::TOP_TO_BOTTOM,
        effects::Order::CENTER_OUT,
        effects::Order::RANDOM,
    };
    constexpr auto DURATIONS = std::array {
        std::chrono::milliseconds { 400 },
        std::chrono::milliseconds { 800 },
        std::chrono::milliseconds { 1200 },
        std::chrono::milliseconds { 1600 },
    };

    auto const effect_names = effects::text_effect_names();
    if (effect_names.empty()) {
      return;
    }
    auto const effect_index = this->effect ? this->effect->get_selected_index().value_or(0) : 0;
    auto const order_index = this->order ? this->order->get_selected_index().value_or(0) : 0;
    auto const duration_index = this->duration ? this->duration->get_selected_index().value_or(1) : 1;
    auto const order = ORDERS[std::min(order_index, ORDERS.size() - 1)];

    auto request = effects::EffectRequest { };
    request.effect = std::string(effect_names[std::min(effect_index, effect_names.size() - 1)]);
    request.targets.push_back(this->view);
    request.duration = DURATIONS[std::min(duration_index, DURATIONS.size() - 1)];
    request.easing = effects::Easing::LINEAR;
    request.settings = effects::CellEffectOptions { order, this->seed++ };
    effects::EffectManager::single->run(std::move(request));
    update_status();
  }

  std::shared_ptr<effects::TextEffectView> view;
  std::shared_ptr<ComboBox> effect;
  std::shared_ptr<ComboBox> order;
  std::shared_ptr<ComboBox> duration;
  std::shared_ptr<TextLine> status;
  std::uint64_t seed = 1;
};

}

std::shared_ptr<DemoPage> make_text_effects_page() {
  return make_component<TextEffectsPage>();
}

}

#else

namespace tui::demo {

std::shared_ptr<DemoPage> make_text_effects_page() {
  return { };
}

}

#endif
