// The button page: one Button and the controls that restyle it live - the
// label, the colors (through the ColorChooser), the state flags, the default
// button and the shadow glyph.

#include "../DemoPage.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CheckBox.h>
#include <tui++/ColorChooser.h>
#include <tui++/ComboBox.h>
#include <tui++/FlowLayout.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Shadow.h>
#include <tui++/TextMetrics.h>
#include <tui++/border/EmptyBorder.h>
#include <tui++/Panel.h>
#include <tui++/Symbols.h>
#include <tui++/TextField.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

struct Settings {
  std::string label = "OK";
  bool enabled = true;
  bool default_button = true;
  bool focus_painted = true;
  bool border_painted = true;
  bool shadow = true;
  std::optional<Char> shadow_symbol;
  std::optional<Color> foreground;
  std::optional<Color> background;
  int click_count = 0;
};

struct ShadowGlyph {
  std::string_view label;
  std::optional<Char> symbol;
};

constexpr ShadowGlyph SHADOW_GLYPHS[] = {
  { "No glyph (blend)", std::nullopt },
  { "░ sparse", Symbols::BLOCK_SPARSE },
  { "▒ middle", Symbols::BLOCK_MIDDLE },
  { "▓ dense", Symbols::BLOCK_DENSE },
  { "█ solid", Symbols::BLOCK_SOLID },
};

std::string on_off(bool value) {
  return value ? "on" : "off";
}

std::string color_hex(std::optional<Color> const &color) {
  if (not color) {
    return "(none)";
  }
  char buffer[8];
  std::snprintf(buffer, sizeof buffer, "#%02X%02X%02X", unsigned(color->red()), unsigned(color->green()), unsigned(color->blue()));
  return buffer;
}

class ColorPreview: public Panel {
public:
  explicit ColorPreview(Dimension const &preferred) {
    set_preferred_size(preferred);
  }

  void set_color(Color const &color) {
    if (this->color != color) {
      this->color = color;
      repaint();
    }
  }

  void paint(Graphics &g) override {
    auto w = get_width();
    auto h = get_height();
    if (w <= 0 or h <= 0) {
      return;
    }
    g.set_color(color);
    g.fill_rect(0, 0, w, h);
  }

private:
  Color color { LIGHT_GRAY_COLOR };
};

class ButtonPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Button";
  }

  std::vector<std::string> description() const override {
    return {
      "One Button restyled live: label, colors through the ColorChooser,",
      "Enabled/Default/FocusPainted/BorderPainted/Shadow and the shadow glyph.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

  void deactivate() override {
    if (auto frame = get_frame()) {
      frame->get_root_pane()->set_default_dutton(nullptr);
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto metrics = screen.get_text_metrics();
    auto cell = metrics->get_char_width(' ');
    auto line = metrics->get_line_height();

    auto make_row = [] {
      auto row = make_component<Panel>();
      row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
      return row;
    };
    auto make_line = [metrics](std::string text) {
      auto preferred = Dimension { metrics->get_width(text), metrics->get_line_height() };
      return make_component<TextLine>(std::vector<std::string> { std::move(text) });
    };

    auto panel = make_component<Panel>();
    panel->set_layout(std::make_shared<BoxLayout>(panel.get(), BoxLayout::Y));
    panel->set_background_color(Color { 214, 219, 230 });
    panel->set_border(std::make_shared<EmptyBorder>(std::max(1, line / 2), 2 * cell, std::max(1, line / 2), 2 * cell));

    auto subject = make_component<Button>(this->settings->label);
    auto label_field = make_component<TextField>(this->settings->label, 24);

    auto fg_preview = make_component<ColorPreview>(Dimension { 3 * cell, line });
    auto fg_hex = make_component<TextLine>(std::vector<std::string> { "" });
    auto fg_choose = make_component<Button>("Choose...");
    auto fg_default = make_component<Button>("Default");

    auto bg_preview = make_component<ColorPreview>(Dimension { 3 * cell, line });
    auto bg_hex = make_component<TextLine>(std::vector<std::string> { "" });
    auto bg_choose = make_component<Button>("Choose...");
    auto bg_default = make_component<Button>("Default");

    auto enabled_box = make_component<CheckBox>("Enabled");
    auto default_box = make_component<CheckBox>("Default");
    auto focus_painted_box = make_component<CheckBox>("Focus Painted");
    auto border_painted_box = make_component<CheckBox>("Border Painted");
    auto shadow_box = make_component<CheckBox>("Shadow");
    auto shadow_glyph = make_component<ComboBox>([&] {
      auto labels = std::vector<std::string> { };
      for (auto &&glyph : SHADOW_GLYPHS) {
        labels.emplace_back(glyph.label);
      }
      return labels;
    }());
    for (auto i = 0U; i != std::size(SHADOW_GLYPHS); ++i) {
      if (SHADOW_GLYPHS[i].symbol == this->settings->shadow_symbol) {
        shadow_glyph->set_selected_index(i);
      }
    }
    auto focus_button = make_component<Button>("Focus");

    auto status = make_component<TextLine>(std::vector<std::string> { "" });

    auto settings = this->settings;
    auto weak_subject = std::weak_ptr<Button> { subject };
    auto effective_foreground = [settings, weak_subject] {
      if (settings->foreground) {
        return settings->foreground;
      }
      auto subject = weak_subject.lock();
      return subject ? laf::LookAndFeel::get<std::optional<Color>>(subject.get(), "Button.ForegroundColor") : std::nullopt;
    };
    auto effective_background = [settings, weak_subject] {
      if (settings->background) {
        return settings->background;
      }
      auto subject = weak_subject.lock();
      return subject ? laf::LookAndFeel::get<std::optional<Color>>(subject.get(), "Button.BackgroundColor") : std::nullopt;
    };

    auto refresh = [settings,
                    weak_subject,
                    weak_status = std::weak_ptr<TextLine> { status },
                    weak_fg_hex = std::weak_ptr<TextLine> { fg_hex },
                    weak_bg_hex = std::weak_ptr<TextLine> { bg_hex },
                    weak_fg_preview = std::weak_ptr<ColorPreview> { fg_preview },
                    weak_bg_preview = std::weak_ptr<ColorPreview> { bg_preview },
                    effective_foreground, effective_background] {
      auto status = weak_status.lock();
      if (not status) {
        return;
      }
      auto subject = weak_subject.lock();
      if (subject) {
        subject->repaint();
      }
      auto text = std::string { "label=\"" + settings->label + "\"" };
      text += " enabled=" + on_off(settings->enabled);
      text += " default=" + on_off(settings->default_button);
      text += " focused=" + on_off(subject and subject->is_focus_owner());
      text += " focus_painted=" + on_off(settings->focus_painted);
      text += " border_painted=" + on_off(settings->border_painted);
      text += " shadow=" + on_off(settings->shadow);
      text += " fg=" + color_hex(effective_foreground());
      text += " bg=" + color_hex(effective_background());
      text += " clicks=" + std::to_string(settings->click_count);
      status->set_text(text);
      if (auto hex = weak_fg_hex.lock()) {
        hex->set_text(color_hex(effective_foreground()));
      }
      if (auto hex = weak_bg_hex.lock()) {
        hex->set_text(color_hex(effective_background()));
      }
      if (auto preview = weak_fg_preview.lock()) {
        preview->set_color(effective_foreground().value_or(LIGHT_GRAY_COLOR));
      }
      if (auto preview = weak_bg_preview.lock()) {
        preview->set_color(effective_background().value_or(LIGHT_GRAY_COLOR));
      }
    };

    subject->set_enabled(settings->enabled);
    subject->set_focus_painted(settings->focus_painted);
    subject->set_border_painted(settings->border_painted);
    if (settings->foreground) {
      subject->set_foreground_color(*settings->foreground);
    }
    if (settings->background) {
      subject->set_background_color(*settings->background);
    }
    auto make_shadow = [settings, cell, line] {
      return Shadow { BLACK_COLOR, 0.5, Point { 2 * cell, std::max(1, line / 2) }, 0, settings->shadow_symbol };
    };
    if (settings->shadow) {
      subject->set_shadow(make_shadow());
    }

    label_field->add_listener([settings, weak_subject, refresh](ChangeEvent &e) {
      settings->label = std::static_pointer_cast<TextField>(e.source)->get_text();
      if (auto subject = weak_subject.lock()) {
        subject->set_text(settings->label);
      }
      refresh();
    });
    label_field->add_listener([weak_subject](ActionEvent &) {
      if (auto subject = weak_subject.lock()) {
        subject->request_focus(FocusEvent::Cause::ACTIVATION);
      }
    });
    subject->add_listener([settings, refresh](ActionEvent &) {
      ++settings->click_count;
      refresh();
    });
    subject->add_listener([refresh](FocusEvent &) {
      refresh();
    });
    subject->add_listener([refresh](ChangeEvent &) {
      refresh();
    });

    auto frame = get_frame();
    auto weak_frame = std::weak_ptr<Frame> { frame };
    fg_choose->add_listener([settings, weak_subject, refresh, effective_foreground, weak_frame](ActionEvent &) {
      auto frame = weak_frame.lock();
      if (not frame) {
        return;
      }
      auto initial = effective_foreground().value_or(Color { 255, 255, 255 });
      if (auto color = ColorChooser::show_dialog(frame, "Foreground Color", initial)) {
        settings->foreground = *color;
        if (auto subject = weak_subject.lock()) {
          subject->set_foreground_color(*color);
        }
        refresh();
      }
    });
    fg_default->add_listener([settings, weak_subject, refresh](ActionEvent &) {
      settings->foreground.reset();
      if (auto subject = weak_subject.lock()) {
        subject->set_foreground_color(laf::LookAndFeel::get<std::optional<Color>>(subject.get(), "Button.ForegroundColor"));
      }
      refresh();
    });
    bg_choose->add_listener([settings, weak_subject, refresh, effective_background, weak_frame](ActionEvent &) {
      auto frame = weak_frame.lock();
      if (not frame) {
        return;
      }
      auto initial = effective_background().value_or(Color { 255, 255, 255 });
      if (auto color = ColorChooser::show_dialog(frame, "Background Color", initial)) {
        settings->background = *color;
        if (auto subject = weak_subject.lock()) {
          subject->set_background_color(*color);
        }
        refresh();
      }
    });
    bg_default->add_listener([settings, weak_subject, refresh](ActionEvent &) {
      settings->background.reset();
      if (auto subject = weak_subject.lock()) {
        subject->set_background_color(laf::LookAndFeel::get<std::optional<Color>>(subject.get(), "Button.BackgroundColor"));
      }
      refresh();
    });

    enabled_box->set_selected(settings->enabled);
    enabled_box->add_listener([settings, weak_subject, refresh](ActionEvent &e) {
      settings->enabled = std::static_pointer_cast<AbstractButton>(e.source)->is_selected();
      if (auto subject = weak_subject.lock()) {
        subject->set_enabled(settings->enabled);
      }
      refresh();
    });
    default_box->set_selected(settings->default_button);
    default_box->add_listener([settings, weak_subject, refresh, weak_frame](ActionEvent &e) {
      settings->default_button = std::static_pointer_cast<AbstractButton>(e.source)->is_selected();
      if (auto frame = weak_frame.lock()) {
        frame->get_root_pane()->set_default_dutton(settings->default_button ? weak_subject.lock() : nullptr);
      }
      refresh();
    });
    focus_painted_box->set_selected(settings->focus_painted);
    focus_painted_box->add_listener([settings, weak_subject, refresh](ActionEvent &e) {
      settings->focus_painted = std::static_pointer_cast<AbstractButton>(e.source)->is_selected();
      if (auto subject = weak_subject.lock()) {
        subject->set_focus_painted(settings->focus_painted);
      }
      refresh();
    });
    border_painted_box->set_selected(settings->border_painted);
    border_painted_box->add_listener([settings, weak_subject, refresh](ActionEvent &e) {
      settings->border_painted = std::static_pointer_cast<AbstractButton>(e.source)->is_selected();
      if (auto subject = weak_subject.lock()) {
        subject->set_border_painted(settings->border_painted);
      }
      refresh();
    });
    shadow_box->set_selected(settings->shadow);
    shadow_box->add_listener([settings, weak_subject, refresh, make_shadow](ActionEvent &e) {
      settings->shadow = std::static_pointer_cast<AbstractButton>(e.source)->is_selected();
      if (auto subject = weak_subject.lock()) {
        subject->set_shadow(settings->shadow ? std::optional<Shadow> { make_shadow() } : std::nullopt);
      }
      refresh();
    });
    shadow_glyph->add_listener([settings, weak_subject, refresh, make_shadow](ActionEvent &e) {
      auto combo = std::static_pointer_cast<ComboBox>(e.source);
      auto index = combo->get_selected_index().value_or(0);
      settings->shadow_symbol = index < std::size(SHADOW_GLYPHS) ? SHADOW_GLYPHS[index].symbol : std::nullopt;
      if (auto subject = weak_subject.lock()) {
        subject->set_shadow(settings->shadow ? std::optional<Shadow> { make_shadow() } : std::nullopt);
      }
      refresh();
    });
    focus_button->add_listener([weak_subject](ActionEvent &) {
      if (auto subject = weak_subject.lock()) {
        subject->request_focus(FocusEvent::Cause::ACTIVATION);
      }
    });

    auto label_row = make_row();
    label_row->add(make_line("Label:"));
    label_row->add(label_field);
    panel->add(label_row);

    auto fg_row = make_row();
    fg_row->add(make_line("Foreground:"));
    fg_row->add(fg_preview);
    fg_row->add(fg_hex);
    fg_row->add(fg_choose);
    fg_row->add(fg_default);
    panel->add(fg_row);

    auto bg_row = make_row();
    bg_row->add(make_line("Background:"));
    bg_row->add(bg_preview);
    bg_row->add(bg_hex);
    bg_row->add(bg_choose);
    bg_row->add(bg_default);
    panel->add(bg_row);

    auto state_row = make_row();
    state_row->add(enabled_box);
    state_row->add(default_box);
    state_row->add(focus_painted_box);
    state_row->add(border_painted_box);
    state_row->add(shadow_box);
    state_row->add(focus_button);
    panel->add(state_row);

    auto glyph_row = make_row();
    glyph_row->add(make_line("Shadow glyph:"));
    glyph_row->add(shadow_glyph);
    panel->add(glyph_row);

    auto subject_row = make_row();
    subject_row->set_border(std::make_shared<EmptyBorder>(std::max(1, line / 2), 2 * cell, std::max(1, line / 2), 2 * cell));
    subject_row->add(subject);
    panel->add(subject_row);

    add(panel, BorderLayout::CENTER);
    add(status, BorderLayout::SOUTH);

    if (settings->default_button and frame) {
      frame->get_root_pane()->set_default_dutton(subject);
    }
    refresh();
  }

private:
  std::shared_ptr<Settings> settings = std::make_shared<Settings>();
};

}

std::shared_ptr<DemoPage> make_button_page() {
  return make_component<ButtonPage>();
}

}
