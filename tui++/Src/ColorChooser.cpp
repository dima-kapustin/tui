#include <tui++/ColorChooser.h>

#include <tui++/Dialog.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Panel.h>
#include <tui++/Popup.h>
#include <tui++/Screen.h>
#include <tui++/Slider.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/Window.h>

#include <tui++/BoxLayout.h>
#include <tui++/BorderLayout.h>
#include <tui++/border/EmptyBorder.h>

#include <tui++/Char.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <tui++/lookandfeel/ColorChooserUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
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

// Closes the chooser's popup when Escape or a press outside of it arrives
// while it is up. The screen-level listener exists only for the popup's pump.
class PopupDismissObserver final: public EventListener<Event> {
  std::weak_ptr<Window> window;

public:
  explicit PopupDismissObserver(std::weak_ptr<Window> const &window) :
      window(window) {
  }

  void event_dispatched(Event &e) override {
    auto window = this->window.lock();
    if (not window or not window->is_showing()) {
      return;
    }
    if (e.id == KeyEvent::KEY_PRESSED and static_cast<KeyEvent &>(e).get_key_code() == KeyEvent::VK_ESCAPE) {
      window->set_visible(false);
      e.consume();
    } else if (e.id == MousePressEvent::MOUSE_PRESSED) {
      if (auto source = std::dynamic_pointer_cast<Component>(e.source); source and (source == window or source->get_containing_window() == window)) {
        return;
      }
      window->set_visible(false);
    }
  }
};

}

// A solid color cell: two cells wide by one line tall (the preview swatch gets
// a larger preferred size from the chooser). A press reports the swatch's
// color; a double click reports it as accepted, which closes a host dialog or
// popup.
class ColorSwatch: public Component {
  Color color;
  std::function<void(Color, bool)> on_press;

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
  ColorSwatch(Color color, std::function<void(Color, bool)> on_press) :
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
    enable_events(EventType::MOUSE_PRESS | EventType::MOUSE_CLICK);
    add_listener([this](MousePressEvent &e) {
      if (e.id == MousePressEvent::MOUSE_PRESSED) {
        this->on_press(this->color, false);
        e.consume();
      }
    });
    add_listener([this](MouseClickEvent &e) {
      if (e.click_count >= 2) {
        this->on_press(this->color, true);
      }
      e.consume();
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

std::shared_ptr<laf::ComponentUI> ColorChooser::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void ColorChooser::init() {
  base::init();

  // The pane's own border and face belong to its UI delegate; the content sits
  // inside one padded panel so the theme border wraps the padding.
  set_layout(std::make_shared<BorderLayout>());
  auto content = make_component<Panel>();
  content->set_layout(std::make_shared<BoxLayout>(content.get(), BoxLayout::Y));
  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width(char32_t('M'));
  auto pad = std::max(1, cell / 2);
  auto gap = std::max(1, metrics->get_line_height() / 4);
  content->set_border(std::make_shared<EmptyBorder>(pad, pad, pad, pad));
  add(content);

  auto row_border = std::make_shared<EmptyBorder>(0, 0, gap, 0);

  // The preview: a larger swatch and the hex spelling of the same color. A
  // double click accepts it, like a preset.
  auto preview_row = make_component<Panel>();
  preview_row->set_layout(std::make_shared<BoxLayout>(preview_row.get(), BoxLayout::X));
  preview_row->set_border(row_border);
  preview = make_component<ColorSwatch>(this->color, [this](Color picked, bool accepted) {
    on_swatch_pressed(picked, accepted);
  });
  preview->set_preferred_size(Dimension { 16 * cell, 2 * metrics->get_line_height() });
  preview_row->add(preview);
  hex_label = make_component<ColorTextLine>();
  preview_row->add(hex_label);
  content->add(preview_row);

  // The three channels: a letter, a slider and a three-digit field. The
  // slider and the field edit the same value; the guard keeps their events
  // from bouncing.
  auto add_channel = [&](std::string const &label, std::shared_ptr<TextField> &field, std::shared_ptr<Slider> &slider) {
    auto row = make_component<Panel>();
    row->set_layout(std::make_shared<BoxLayout>(row.get(), BoxLayout::X));
    row->set_border(row_border);
    row->add(make_component<ColorTextLine>(label));
    slider = make_component<Slider>(0, 255);
    slider->set_preferred_size(Dimension { 12 * cell, metrics->get_line_height() });
    row->add(slider);
    field = make_component<TextField>(3);
    row->add(field);
    content->add(row);
  };
  add_channel("R", red_field, red_slider);
  add_channel("G", green_field, green_slider);
  add_channel("B", blue_field, blue_slider);

  // The preset grid: two rows of eight swatches over the common colors.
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
      auto swatch = make_component<ColorSwatch>(presets[row * 8 + column], [this](Color picked, bool accepted) {
        on_swatch_pressed(picked, accepted);
      });
      swatch_row->add(swatch);
      this->swatches.push_back(swatch);
    }
    content->add(swatch_row);
  }

  for (auto field : { red_field, green_field, blue_field }) {
    field->add_listener([this](ChangeEvent &) {
      on_fields_changed();
    });
  }
  for (auto slider : { red_slider, green_slider, blue_slider }) {
    slider->get_model()->add_listener([this](ChangeEvent &) {
      on_sliders_changed();
    });
  }

  update_controls();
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
    update_controls();
    update_preview();
    fire_event<ChangeEvent>(shared_from_this());
  }
}

void ColorChooser::accept() {
  fire_event<ActionEvent>(shared_from_this(), ACCEPT_COMMAND, ActionEvent::NO_MODIFIERS);
}

void ColorChooser::update_controls() {
  updating = true;
  red_field->set_text(std::to_string(int(color.red())));
  green_field->set_text(std::to_string(int(color.green())));
  blue_field->set_text(std::to_string(int(color.blue())));
  red_slider->set_value(int(color.red()));
  green_slider->set_value(int(color.green()));
  blue_slider->set_value(int(color.blue()));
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
  int red, green, blue;
  if (not parse_channel(red_field->get_text(), red) //
      or not parse_channel(green_field->get_text(), green) //
      or not parse_channel(blue_field->get_text(), blue)) {
    return;
  }
  auto picked = Color { red, green, blue };
  if (picked == color) {
    return;
  }
  color = picked;
  updating = true;
  red_slider->set_value(red);
  green_slider->set_value(green);
  blue_slider->set_value(blue);
  updating = false;
  update_preview();
  fire_event<ChangeEvent>(shared_from_this());
}

void ColorChooser::on_sliders_changed() {
  if (updating) {
    return;
  }
  auto picked = Color {
      std::uint8_t(red_slider->get_value()),
      std::uint8_t(green_slider->get_value()),
      std::uint8_t(blue_slider->get_value()) };
  if (picked == color) {
    return;
  }
  color = picked;
  updating = true;
  red_field->set_text(std::to_string(int(color.red())));
  green_field->set_text(std::to_string(int(color.green())));
  blue_field->set_text(std::to_string(int(color.blue())));
  updating = false;
  update_preview();
  fire_event<ChangeEvent>(shared_from_this());
}

void ColorChooser::on_swatch_pressed(Color color, bool accepted) {
  set_color(color);
  if (accepted) {
    accept();
  }
}

std::optional<Color> ColorChooser::show_dialog(std::shared_ptr<Frame> const &owner, std::string const &title, Color initial) {
  auto dialog = make_component<Dialog>(owner, title, Dialog::ModalityType::APPLICATION_MODAL);
  auto chooser = make_component<ColorChooser>();
  chooser->set_color(initial);
  dialog->set_caption(title);
  dialog->add(chooser);
  dialog->set_buttons(Dialog::ButtonSet::OK_CANCEL);

  auto result = std::optional<Color> { };
  // Every listener capture is weak: the buttons own their listeners, and a
  // strong capture of the dialog (or of the chooser, which the dialog owns)
  // would make the whole dialog tree own itself and never free.
  auto weak_dialog = std::weak_ptr<Dialog> { dialog };
  auto weak_chooser = std::weak_ptr<ColorChooser> { chooser };
  chooser->add_listener([&result, weak_chooser, weak_dialog](ActionEvent &) {
    if (auto chooser = weak_chooser.lock()) {
      result = chooser->get_color();
    }
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });

  dialog->pack();
  dialog->set_location_relative_to(owner);
  dialog->set_visible(true);
  if (dialog->get_result() == Dialog::StandardButton::OK) {
    result = chooser->get_color();
  }
  return result;
}

std::optional<Color> ColorChooser::show_popup(std::shared_ptr<Component> const &owner, Point const &location, Color initial) {
  auto chooser = make_component<ColorChooser>();
  chooser->set_color(initial);
  auto popup = Popup { owner, chooser, location.x, location.y };
  auto window = popup.get_window();
  // A popup is born unfocusable; the fields inside need the keyboard, so the
  // chooser's popup takes the focus like a dialog does.
  window->set_focusable_window_state(true);

  auto result = std::optional<Color> { };
  auto weak_window = std::weak_ptr<Window> { window };
  auto weak_chooser = std::weak_ptr<ColorChooser> { chooser };
  chooser->add_listener([&result, weak_chooser, weak_window](ActionEvent &) {
    if (auto chooser = weak_chooser.lock()) {
      result = chooser->get_color();
    }
    if (auto window = weak_window.lock()) {
      window->set_visible(false);
    }
  });

  auto dismiss = std::make_shared<PopupDismissObserver>(window);
  screen.add_listener(EventType::KEY | EventType::MOUSE_PRESS, dismiss);
  popup.show();
  if (window->is_showing()) {
    screen.run_modal_event_loop(window);
  }
  screen.remove_listener(dismiss);
  return result;
}

}
