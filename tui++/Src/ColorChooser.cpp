#include <tui++/ColorChooser.h>

#include <tui++/Button.h>
#include <tui++/Dialog.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>

#include <tui++/BoxLayout.h>
#include <tui++/border/EmptyBorder.h>

#include <tui++/Char.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <algorithm>
#include <charconv>
#include <cstdio>

namespace tui {

namespace {

// Parses one R/G/B field into `value`, clamped to 0..255. A field that is
// empty or not a whole number is invalid, so get_color falls back to the last
// valid color while the user is still typing.
bool parse_channel(std::string const &text, int &value) {
  auto first = text.data();
  auto last = first + text.size();
  auto parsed = std::from_chars(first, last, value);
  if (parsed.ec != std::errc { } or parsed.ptr != last) {
    return false;
  }
  value = std::clamp(value, 0, 255);
  return true;
}

}

// A solid color cell: two cells wide by one line tall (the preview swatch gets
// a larger preferred size from the chooser). A press reports the swatch's
// color; the swatch itself never takes the focus.
class ColorSwatch: public Component {
  Color color;
  std::function<void(Color)> on_press;

public:
  void set_color(Color const &color) {
    if (this->color != color) {
      this->color = color;
      repaint();
    }
  }

  void paint(Graphics &g) override {
    g.set_background_color(this->color);
    g.fill_rect(0, 0, get_width(), get_height());
  }

protected:
  ColorSwatch(Color color, std::function<void(Color)> on_press) :
      color(color), on_press(std::move(on_press)) {
  }

  // set_focusable and enable_events resolve shared_from_this (the focus map,
  // the containing window), which only works after make_component took
  // ownership: init runs then.
  void init() override {
    Component::init();
    auto metrics = screen.get_text_metrics();
    auto cell = metrics->get_char_width(char32_t('M'));
    set_preferred_size(Dimension { 2 * cell, metrics->get_line_height() });
    set_focusable(false);
    enable_events(EventType::MOUSE_PRESS);
    add_listener([this](MousePressEvent &e) {
      if (e.id == MousePressEvent::MOUSE_PRESSED) {
        this->on_press(this->color);
        e.consume();
      }
    });
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);
};

// A single line of text (an R/G/B label or the hex spelling), sized to its
// content from the text metrics.
class ColorTextLine: public Component {
  std::string text;

public:
  void set_text(std::string const &text) {
    if (this->text != text) {
      this->text = text;
      update_preferred_size();
      repaint();
    }
  }

  void paint(Graphics &g) override {
    g.draw_string(this->text, 0, 0);
  }

protected:
  ColorTextLine(std::string const &text = "") :
      text(text) {
    update_preferred_size();
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);

private:
  void update_preferred_size() {
    auto metrics = screen.get_text_metrics();
    set_preferred_size(Dimension { metrics->get_width(this->text), metrics->get_line_height() });
  }
};

ColorChooser::ColorChooser() = default;

void ColorChooser::init() {
  base::init();

  set_layout(std::make_shared<BoxLayout>(this, BoxLayout::Y));
  set_border(std::make_shared<EmptyBorder>(1, 1, 1, 1));

  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width(char32_t('M'));

  // The preset grid: two rows of eight swatches over the common colors. Each
  // swatch reports its color back here, so the chooser owns the swatches and
  // the callback only reads the color it was handed, never the vector the
  // loop below is filling.
  constexpr Color presets[] = {
    BLACK_COLOR, RED_COLOR, GREEN_COLOR, YELLOW_COLOR,
    BLUE_COLOR, MAGENTA_COLOR, CYAN_COLOR, GRAY_COLOR,
    DARK_GRAY_COLOR, LIGHT_GRAY_COLOR, LIGHT_RED_COLOR, LIGHT_GREEN_COLOR,
    LIGHT_YELLOW_COLOR, LIGHT_BLUE_COLOR, LIGHT_MAGENTA_COLOR, LIGHT_CYAN_COLOR,
  };
  for (auto row = 0; row != 2; ++row) {
    auto swatch_row = make_component<Panel>();
    swatch_row->set_layout(std::make_shared<BoxLayout>(swatch_row.get(), BoxLayout::X));
    for (auto column = 0; column != 8; ++column) {
      auto swatch = make_component<ColorSwatch>(presets[row * 8 + column], [this](Color picked) {
        set_color(picked);
      });
      swatch_row->add(swatch);
      this->swatches.push_back(swatch);
    }
    add(swatch_row);
  }

  // The three RGB fields, one column of three cells each, with a one-letter
  // label before every field.
  auto rgb_row = make_component<Panel>();
  rgb_row->set_layout(std::make_shared<BoxLayout>(rgb_row.get(), BoxLayout::X));
  red_field = make_component<TextField>(3);
  green_field = make_component<TextField>(3);
  blue_field = make_component<TextField>(3);
  rgb_row->add(make_component<ColorTextLine>("R"));
  rgb_row->add(red_field);
  rgb_row->add(make_component<ColorTextLine>("G"));
  rgb_row->add(green_field);
  rgb_row->add(make_component<ColorTextLine>("B"));
  rgb_row->add(blue_field);
  add(rgb_row);

  // The preview: a larger swatch and the hex spelling of the same color.
  auto preview_row = make_component<Panel>();
  preview_row->set_layout(std::make_shared<BoxLayout>(preview_row.get(), BoxLayout::X));
  preview = make_component<ColorSwatch>(this->color, [](Color) {});
  preview->set_preferred_size(Dimension { 8 * cell, metrics->get_line_height() });
  preview_row->add(preview);
  hex_label = make_component<ColorTextLine>();
  preview_row->add(hex_label);
  add(preview_row);

  for (auto field : { red_field, green_field, blue_field }) {
    field->add_listener([this](ChangeEvent &) {
      on_fields_changed();
    });
  }

  update_fields();
  update_preview();
}

Color ColorChooser::get_color() const {
  int red, green, blue;
  if (parse_channel(red_field->get_text(), red) //
      and parse_channel(green_field->get_text(), green) //
      and parse_channel(blue_field->get_text(), blue)) {
    return Color { red, green, blue };
  }
  return this->color;
}

void ColorChooser::set_color(Color const &color) {
  if (this->color != color) {
    this->color = color;
    update_fields();
    update_preview();
    fire_event<ChangeEvent>(shared_from_this());
  }
}

void ColorChooser::update_fields() {
  updating = true;
  red_field->set_text(std::to_string(int(color.red())));
  green_field->set_text(std::to_string(int(color.green())));
  blue_field->set_text(std::to_string(int(color.blue())));
  updating = false;
}

void ColorChooser::update_preview() {
  preview->set_color(color);
  char hex[8];
  std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", int(color.red()), int(color.green()), int(color.blue()));
  hex_label->set_text(hex);
}

void ColorChooser::on_fields_changed() {
  if (updating) {
    return;
  }
  auto picked = get_color();
  if (picked != color) {
    color = picked;
    update_preview();
    fire_event<ChangeEvent>(shared_from_this());
  }
}

std::optional<Color> ColorChooser::show_dialog(std::shared_ptr<Frame> const &owner, std::string const &title, Color initial) {
  auto dialog = make_component<Dialog>(owner, title, Dialog::ModalityType::APPLICATION_MODAL);

  auto content = make_component<Panel>();
  content->set_layout(std::make_shared<BoxLayout>(content.get(), BoxLayout::Y));
  auto chooser = make_component<ColorChooser>();
  chooser->set_color(initial);
  content->add(chooser);

  auto buttons = make_component<Panel>();
  buttons->set_layout(std::make_shared<BoxLayout>(buttons.get(), BoxLayout::X));
  auto ok = make_component<Button>("OK");
  auto cancel = make_component<Button>("Cancel");
  buttons->add(ok);
  buttons->add(cancel);
  content->add(buttons);
  dialog->add(content);
  dialog->get_root_pane()->set_default_dutton(ok);

  auto result = std::make_shared<std::optional<Color>>();
  // Every listener capture is weak: the buttons own their listeners, and a
  // strong capture of the dialog (or of the chooser, which the dialog owns)
  // would make the whole dialog tree own itself and never free.
  auto weak_dialog = std::weak_ptr<Dialog> { dialog };
  auto weak_chooser = std::weak_ptr<ColorChooser> { chooser };
  ok->add_listener([result, weak_chooser, weak_dialog](ActionEvent &) {
    if (auto chooser = weak_chooser.lock()) {
      *result = chooser->get_color();
    }
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });
  cancel->add_listener([weak_dialog](ActionEvent &) {
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });
  dialog->add_listener([weak_dialog](KeyEvent &e) {
    if (e.id == KeyEvent::KEY_PRESSED and e.get_key_code() == KeyEvent::VK_ESCAPE) {
      if (auto dialog = weak_dialog.lock()) {
        dialog->set_visible(false);
      }
      e.consume();
    }
  });

  dialog->pack();
  dialog->set_location_relative_to(owner);
  dialog->set_visible(true);
  return *result;
}

}
