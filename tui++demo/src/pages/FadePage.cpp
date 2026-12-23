// The fade page: a front card over a striped stage, or over an opaque base
// card when Show base card is on. The slider sets the front card's opacity
// directly; Fade in / Fade out drive the "fade" plugin and Cross-fade drives
// the "cross-fade" plugin over both cards.

#include "../DemoPage.h"
#include "../TextLine.h"
#include "Pages.h"

#if defined(TUI_DEMO_EFFECTS)

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/Component.h>
#include <tui++/FlowLayout.h>
#include <tui++/Graphics.h>
#include <tui++/OverlayLayout.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/Slider.h>
#include <tui++/TextMetrics.h>
#include <tui++/effects/EffectManager.h>
#include <tui++/effects/Plugins.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

// The backdrop under the front card: alternating horizontal stripes, so a
// translucent card shows the stage through its face.
class Stage final: public Panel {
public:
  void paint(Graphics &g) override {
    auto metrics = screen.get_text_metrics();
    auto const row_height = std::max(1, metrics ? metrics->get_line_height() : 1);
    auto const first = Color { 30, 40, 60 };
    auto const second = Color { 46, 62, 92 };
    g.set_foreground_color(std::nullopt);
    for (auto y = 0; y < get_height(); y += row_height) {
      g.set_background_color((y / row_height) % 2 == 0 ? first : second);
      g.fill_rect(0, y, get_width(), std::min(row_height, get_height() - y));
    }
    // Component::paint (not Panel::paint) paints the children without
    // refilling the face the stripes were just drawn on.
    Component::paint(g);
  }
};

// A card with a flat face and centered text; its colors live in the
// component's own properties so the look-and-feel sees them.
class Card final: public Panel {
public:
  Card(std::string title, std::vector<std::string> lines, Color face, Color ink) :
      title(std::move(title)), lines(std::move(lines)) {
    set_opaque(true);
    set_background_color(face);
    set_foreground_color(ink);
  }

  void paint(Graphics &g) override {
    Panel::paint(g);
    auto metrics = screen.get_text_metrics();
    if (not metrics) {
      return;
    }
    g.set_font(metrics->get_font());
    auto const line_height = std::max(1, metrics->get_line_height());
    auto const rows = int(this->lines.size()) + 1;
    auto y = std::max(0, (get_height() - rows * line_height) / 2);
    auto draw_centered = [&](std::string_view text, Attributes attributes) {
      auto const x = std::max(0, (get_width() - metrics->get_width(text)) / 2);
      g.draw_string(text, x, y, attributes);
      y += line_height;
    };
    draw_centered(this->title, Attributes { Attribute::BOLD });
    for (auto const &line : this->lines) {
      draw_centered(line, Attributes { });
    }
  }

private:
  std::string title;
  std::vector<std::string> lines;
};

class FadePage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Fade";
  }

  std::vector<std::string> description() const override {
    return {
      "Subtree opacity on the text and sixel screens: the front card composites",
      "over the striped stage, or over an opaque base card for a cross-fade.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

  void deactivate() override {
    if (this->front) {
      effects::EffectManager::single->stop(this->front.get());
    }
    if (this->base) {
      effects::EffectManager::single->stop(this->base.get());
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto intro = make_component<TextLine>(std::vector<std::string> {
        "Opacity: slider, Fade in/out and Cross-fade",
        "The front card floats over the striped stage; Show base card puts an opaque card beneath it.",
    });
    add(intro, BorderLayout::NORTH);

    auto metrics = screen.get_text_metrics();
    auto const cell_width = std::max(1, metrics ? metrics->get_char_width('M') : 1);
    auto const cell_height = std::max(1, metrics ? metrics->get_line_height() : 1);
    auto const screen_columns = std::max(20, screen.get_size().width / cell_width);
    auto const card_size = Dimension { std::min(36, std::max(20, screen_columns - 30)) * cell_width, 6 * cell_height };

    auto stage = make_component<Stage>();
    stage->set_layout(std::make_shared<OverlayLayout>(stage.get()));
    this->front = make_component<Card>(
        "Front card",
        std::vector<std::string> { "Fades over what is beneath it.", "Glyphs blend through the backdrop." },
        Color { 40, 80, 160 },
        Color { 240, 245, 255 });
    this->base = make_component<Card>(
        "Base card",
        std::vector<std::string> { "Opaque card under a cross-fade.", "Toggle Show base card." },
        Color { 170, 60, 40 },
        Color { 255, 245, 220 });
    for (auto const &card : { this->front, this->base }) {
      card->set_preferred_size(card_size);
      card->set_minimum_size(card_size);
      card->set_maximum_size(card_size);
    }
    // The overlay paints the last child first: front goes first so it paints
    // over the base.
    stage->add(this->front);
    stage->add(this->base);
    add(stage, BorderLayout::CENTER);

    auto controls = make_component<Panel>();
    controls->set_layout(std::make_shared<BoxLayout>(controls.get(), BoxLayout::Y));
    auto row = make_component<Panel>();
    row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 1, 0));

    auto opacity_label = make_component<TextLine>(std::vector<std::string> { "Opacity:" });
    this->slider = make_component<Slider>(0, 100);
    this->slider->set_preferred_size(Dimension { 20 * cell_width, cell_height });
    sync_slider(int(std::lround(this->opacity * 100.0)));
    auto fade_in = make_component<Button>("Fade in");
    auto fade_out = make_component<Button>("Fade out");
    auto cross_fade = make_component<Button>("Cross-fade");
    this->base_toggle = make_component<CheckBox>("Show base card");
    this->base_toggle->set_selected(this->base_shown);

    row->add(opacity_label);
    row->add(this->slider);
    row->add(fade_in);
    row->add(fade_out);
    row->add(cross_fade);
    row->add(this->base_toggle);
    controls->add(row);

    this->status = make_component<TextLine>(std::vector<std::string> { });
    controls->add(this->status);
    add(controls, BorderLayout::SOUTH);

    this->slider->get_model()->add_listener([this](ChangeEvent &) {
      if (this->syncing) {
        return;
      }
      this->opacity = this->slider->get_value() / 100.0;
      if (this->front) {
        effects::EffectManager::single->stop(this->front.get());
        this->front->set_opacity(this->opacity);
      }
      if (this->base and this->base_shown) {
        effects::EffectManager::single->stop(this->base.get());
        this->base->set_opacity(1.0);
      }
      update_status();
    });
    fade_in->add_listener([this](ActionEvent &) {
      run_fade(0.0, 1.0);
    });
    fade_out->add_listener([this](ActionEvent &) {
      run_fade(1.0, 0.0);
    });
    cross_fade->add_listener([this](ActionEvent &) {
      run_cross_fade();
    });
    this->base_toggle->add_listener([this](ActionEvent &) {
      this->base_shown = this->base_toggle->is_selected();
      if (this->base) {
        effects::EffectManager::single->stop(this->base.get());
        this->base->set_opacity(1.0);
        this->base->set_visible(this->base_shown);
      }
      update_status();
    });

    apply_state();
    update_status();
  }

private:
  void sync_slider(int value) {
    if (not this->slider) {
      return;
    }
    this->syncing = true;
    this->slider->set_value(value);
    this->syncing = false;
  }

  // Reapplies the page state build() kept across a backend switch.
  void apply_state() {
    if (this->front) {
      this->front->set_opacity(this->opacity);
    }
    if (this->base) {
      this->base->set_opacity(1.0);
      this->base->set_visible(this->base_shown);
    }
    sync_slider(int(std::lround(this->opacity * 100.0)));
  }

  void run_fade(double from, double to) {
    if (not this->front) {
      return;
    }
    if (this->base and this->base_shown) {
      effects::EffectManager::single->stop(this->base.get());
      this->base->set_opacity(1.0);
    }
    auto request = effects::EffectRequest { };
    request.effect = "fade";
    request.targets.push_back(this->front);
    request.duration = std::chrono::milliseconds { 900 };
    request.from = from;
    request.to = to;
    request.easing = effects::Easing::SINE_IN_OUT;
    effects::EffectManager::single->run(std::move(request));
    this->opacity = to;
    sync_slider(int(std::lround(to * 100.0)));
    update_status();
  }

  void run_cross_fade() {
    if (not this->front or not this->base) {
      return;
    }
    this->base_shown = true;
    if (this->base_toggle) {
      this->base_toggle->set_selected(true);
    }
    this->base->set_visible(true);
    auto request = effects::EffectRequest { };
    request.effect = "cross-fade";
    request.targets.push_back(this->base);
    request.targets.push_back(this->front);
    request.duration = std::chrono::milliseconds { 1000 };
    request.easing = effects::Easing::SINE_IN_OUT;
    effects::EffectManager::single->run(std::move(request));
    this->opacity = 1.0;
    sync_slider(100);
    update_status();
  }

  void update_status() {
    if (not this->status) {
      return;
    }
    auto text = std::string { "front opacity " } + std::to_string(int(std::lround(this->opacity * 100))) + "% over the "
        + (this->base_shown ? "opaque base card" : "striped stage");
    this->status->set_text(std::move(text));
  }

  std::shared_ptr<Card> front;
  std::shared_ptr<Card> base;
  std::shared_ptr<Slider> slider;
  std::shared_ptr<CheckBox> base_toggle;
  std::shared_ptr<TextLine> status;
  double opacity = 1.0;
  bool base_shown = false;
  bool syncing = false;
};

}

std::shared_ptr<DemoPage> make_fade_page() {
  return make_component<FadePage>();
}

}

#else

namespace tui::demo {

std::shared_ptr<DemoPage> make_fade_page() {
  return { };
}

}

#endif
