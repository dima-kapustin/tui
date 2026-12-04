// Button demo for tui++: one Button, and the controls that restyle it live.
//
//     ButtonDemo            text screen  (cell-based escape sequences)
//     ButtonDemo text       same as the default
//     ButtonDemo sixel      sixel screen (pixel-based graphics)
//
// The subject is a single Button (labelled "OK" and the frame's default
// button), below the controls that restyle it. The rows drive every property
// the look-and-feel honors:
//   - the Label field renames the button as you type (Enter focuses it),
//   - the Foreground/Background rows pick the button's colors through the
//     ColorChooser dialog, or reset them to the theme's. A focused button
//     paints a program's pair swapped (that is its focus face); the theme's
//     focused colors win while the button still uses the theme's pair,
//   - the State row toggles Enabled / Default / FocusPainted / BorderPainted /
//     Shadow (on at start: a black shadow at 50% under the button) and hands
//     the focus back to the button,
//   - the Shadow glyph combo picks how the shadow paints its cells: a block
//     shade from Symbols (sparse, middle, dense, solid) drawn in the shadow
//     color, or the plain color blend. A pressed shadowed button moves its
//     face into the shadow's room, so the click reads as physical,
//   - the bottom status line summarizes the whole state after each change.
//
// The Look & Feel menu (File > Look & Feel) switches between the text and
// sixel backends without restarting: picking the other backend stops the
// event loop, the tree is torn down and rebuilt on the new screen, and the
// Settings struct survives the rebuild so every choice carries over. Quit
// with File > Quit (Ctrl+Q).

#include <tui++/AbstractButton.h>
#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/CheckBox.h>
#include <tui++/Color.h>
#include <tui++/ColorChooser.h>
#include <tui++/ComboBox.h>
#include <tui++/Dimension.h>
#include <tui++/Event.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/KeyStroke.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/MenuSelectionManager.h>
#include <tui++/Panel.h>
#include <tui++/Point.h>
#include <tui++/PopupMenu.h>
#include <tui++/Screen.h>
#include <tui++/Shadow.h>
#include <tui++/Symbols.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>

#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/border/EmptyBorder.h>

#include <tui++/terminal/Terminal.h>

#include <tui++/util/log.h>

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tui;

namespace {

// The settings the demo carries across a backend switch: nothing here points
// at a component, so the whole tree can be thrown away and rebuilt from these.
struct Settings {
  std::string backend = "text";
  std::optional<std::string> requested_backend;
  std::string label = "OK";
  bool enabled = true;
  bool default_button = true;
  bool focus_painted = true;
  bool border_painted = true;
  bool shadow = true;
  // The glyph the shadow paints its cells with (a block shade from Symbols),
  // or nothing for the color blend; see SHADOW_GLYPHS.
  std::optional<Char> shadow_symbol;
  std::optional<Color> foreground;
  std::optional<Color> background;
  int click_count = 0;
};

// What a rebuilt tree hands back: the frame to show, and the look-and-feel
// menu's ButtonGroup, which must outlive the menu items.
struct Demo {
  std::shared_ptr<Frame> frame;
  std::shared_ptr<ButtonGroup> laf_group;
};

// What the shadow glyph combo offers: the block shades from Symbols, in
// light-to-solid order, or no glyph for the color blend.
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

// One line of the demo's own text (a label, a color hex, the status line): a
// panel that paints its string, sized at construction so the caller controls
// how much room it takes.
class TextLine: public Panel {
  std::string text;

public:
  TextLine(std::string text, Dimension const &preferred) :
      text(std::move(text)) {
    set_preferred_size(preferred);
  }

  void set_text(std::string const &text) {
    if (this->text != text) {
      this->text = text;
      repaint();
    }
  }

  void paint(Graphics &g) override {
    g.draw_string(text, 0, 0);
  }
};

// A small swatch that fills itself with one color, the way a color chooser's
// preview does.
class ColorPreview: public Panel {
  Color color { LIGHT_GRAY_COLOR };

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
};

std::string on_off(bool value) {
  return value ? "on" : "off";
}

// "#RRGGBB", or "(none)" for a color that is not set.
std::string color_hex(std::optional<Color> const &color) {
  if (not color) {
    return "(none)";
  }
  char buffer[8];
  std::snprintf(buffer, sizeof buffer, "#%02X%02X%02X", unsigned(color->red()), unsigned(color->green()), unsigned(color->blue()));
  return buffer;
}

// Builds the demo tree on the currently selected backend and shows it.
Demo build_demo(std::shared_ptr<Settings> const &settings) {
  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width(' ');
  auto line = metrics->get_line_height();

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());

  // ---- the menu bar: File > Quit, plus the Look & Feel switch ----
  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  auto quit = make_component<MenuItem>("Quit", Char { 'Q' });
  quit->set_accelerator(KeyStroke { KeyEvent::VK_Q, InputEvent::CTRL_DOWN });
  quit->add_listener([](ActionEvent &) {
    terminal.shutdown();
  });
  file_menu->add(quit);

  // Choosing the other backend records the request and stops the loop; main
  // tears the tree down and rebuilds it for the new screen.
  auto laf_menu = laf::create_look_and_feel_menu(settings->backend, [settings](std::string backend) {
    settings->requested_backend = std::move(backend);
    terminal.shutdown();
  });

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(laf_menu.menu);
  frame->set_menu_bar(menu_bar);

  // Demo-style popup wiring (see the MenuBar demo): a click on a top-level
  // menu opens its popup and closes the other's; a re-click of a menu whose
  // popup this wiring opened closes it again. A popup the hover-switch opened
  // stays open: by the time the pointer reaches a menu the user is about to
  // click, its popup may already be showing, and that click must not close it.
  auto menus = std::vector<std::shared_ptr<Menu>> { file_menu, laf_menu.menu };
  for (auto &&menu : menus) {
    auto weak_self = std::weak_ptr<Menu> { menu };
    auto weak_others = std::vector<std::weak_ptr<Menu>> { };
    for (auto &&other : menus) {
      if (other != menu) {
        weak_others.emplace_back(other);
      }
    }
    auto clicked_open = std::make_shared<bool>(false);
    if (auto popup_menu = menu->get_popup_menu()) {
      popup_menu->add_listener([clicked_open](PopupMenuEvent &e) {
        if (e.id == PopupMenuEvent::BECOMES_INVISIBLE) {
          *clicked_open = false;
        }
      });
    }
    menu->add_listener([weak_self, weak_others, clicked_open](MousePressEvent &e) {
      if (e.id != MousePressEvent::MOUSE_RELEASED) {
        return;
      }
      auto self = weak_self.lock();
      if (not self) {
        return;
      }
      if (self->is_popup_menu_visible() and *clicked_open) {
        self->set_popup_menu_visible(false);
      } else if (not self->is_popup_menu_visible()) {
        for (auto &&weak_other : weak_others) {
          if (auto other = weak_other.lock()) {
            other->set_popup_menu_visible(false);
          }
        }
        self->set_popup_menu_visible(true);
        *clicked_open = true;
      }
      self->set_armed(true);
      self->repaint();
      e.consume();
    });
  }

  // ---- the content ----
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto make_row = [] {
    auto row = make_component<Panel>();
    row->set_layout(std::make_shared<BoxLayout>(row.get(), BoxLayout::X));
    return row;
  };
  auto make_line = [metrics](std::string text) {
    auto preferred = Dimension { metrics->get_width(text), metrics->get_line_height() };
    return make_component<TextLine>(std::move(text), preferred);
  };

  auto panel = make_component<Panel>();
  panel->set_layout(std::make_shared<BoxLayout>(panel.get(), BoxLayout::Y));
  // The demo's own surface: lighter than a shadow's blend and darker than the
  // theme's button face, so both the face and its shadow read as separate
  // tones (the shadow is the face shaded towards black, see Shadow).
  panel->set_background_color(Color { 214, 219, 230 });
  panel->set_border(std::make_shared<EmptyBorder>(std::max(1, line / 2), 2 * cell, std::max(1, line / 2), 2 * cell));

  // The subject of the demo, and the field that renames it.
  auto subject = make_component<Button>(settings->label);
  auto label_field = make_component<TextField>(settings->label, 24);

  // The foreground/background rows: a swatch, the hex value, a chooser and a
  // reset to the theme's value.
  auto fg_preview = make_component<ColorPreview>(Dimension { 3 * cell, line });
  auto fg_hex = make_component<TextLine>("", Dimension { metrics->get_width("#000000"), line });
  auto fg_choose = make_component<Button>("Choose...");
  auto fg_default = make_component<Button>("Default");

  auto bg_preview = make_component<ColorPreview>(Dimension { 3 * cell, line });
  auto bg_hex = make_component<TextLine>("", Dimension { metrics->get_width("#000000"), line });
  auto bg_choose = make_component<Button>("Choose...");
  auto bg_default = make_component<Button>("Default");

  // The state row's check boxes and the focus hand-back.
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
    if (SHADOW_GLYPHS[i].symbol == settings->shadow_symbol) {
      shadow_glyph->set_selected_index(i);
    }
  }
  auto focus_button = make_component<Button>("Focus");

  auto status = make_component<TextLine>("", Dimension { 0, line });

  // The color the button actually draws: the custom override, or the theme's.
  //
  // The listeners below capture every tree component weakly: a listener its
  // own component owns must not keep the tree alive, or a rebuild on a
  // backend switch would leak the whole old tree (listener -> refresh ->
  // subject -> listener).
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
    // A color change is a plain property write, which does not repaint by
    // itself; the subject paints again with the new colors right away.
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
    text += " backend=" + settings->backend;
    text += " clicks=" + std::to_string(settings->click_count);
    status->set_text(text);
    if (auto fg_hex = weak_fg_hex.lock()) {
      fg_hex->set_text(color_hex(effective_foreground()));
    }
    if (auto bg_hex = weak_bg_hex.lock()) {
      bg_hex->set_text(color_hex(effective_background()));
    }
    if (auto fg_preview = weak_fg_preview.lock()) {
      fg_preview->set_color(effective_foreground().value_or(LIGHT_GRAY_COLOR));
    }
    if (auto bg_preview = weak_bg_preview.lock()) {
      bg_preview->set_color(effective_background().value_or(LIGHT_GRAY_COLOR));
    }
  };

  // Apply the settings to the live subject.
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

  // ---- the listeners ----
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

  fg_choose->add_listener([settings, weak_subject, refresh, effective_foreground, weak_frame = std::weak_ptr<Frame> { frame }](ActionEvent &) {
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

  bg_choose->add_listener([settings, weak_subject, refresh, effective_background, weak_frame = std::weak_ptr<Frame> { frame }](ActionEvent &) {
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
  default_box->add_listener([settings, weak_subject, refresh, weak_frame = std::weak_ptr<Frame> { frame }](ActionEvent &e) {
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

  // ---- assemble the panel ----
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

  auto shadow_glyph_row = make_row();
  shadow_glyph_row->add(make_line("Shadow glyph:"));
  shadow_glyph_row->add(shadow_glyph);
  panel->add(shadow_glyph_row);

  // The subject under its controls: the demo restyles it from the rows above.
  // The row's padding leaves the shadow its own space: the shadow falls on the
  // panel background around the button, never on another widget.
  auto subject_row = make_row();
  subject_row->set_border(std::make_shared<EmptyBorder>(std::max(1, line / 2), 2 * cell, std::max(1, line / 2), 2 * cell));
  subject_row->add(subject);
  panel->add(subject_row);

  content->add(panel, BorderLayout::CENTER);
  content->add(status, BorderLayout::SOUTH);

  content->add_listener([menus](MousePressEvent &e) {
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    for (auto &&menu : menus) {
      if (menu->is_popup_menu_visible()) {
        menu->set_popup_menu_visible(false);
      }
    }
  });

  // ---- default button, then show and focus ----
  if (settings->default_button) {
    frame->get_root_pane()->set_default_dutton(subject);
  }

  frame->set_visible(true);
  if (settings->enabled) {
    subject->request_focus(FocusEvent::Cause::ACTIVATION);
  } else {
    label_field->request_focus(FocusEvent::Cause::ACTIVATION);
  }
  refresh();

  return Demo { frame, laf_menu.group };
}

int usage(const char *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "Button demo for tui++. Builds one component tree (a Frame with a\n"
               "Button and the controls that restyle it live) and runs it on the\n"
               "selected terminal backend:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write an ordered history of dispatched events and\n"
               "                repaints to stderr (-v is the same)\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto settings = std::make_shared<Settings>();
  auto trace = false;
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      settings->backend.assign(arg);
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << settings->backend << ')');
  }

  // One tree per backend: rebuild after the Look & Feel menu requests a
  // switch, carrying the settings across. terminal.set_type recreates the
  // screen (and its quit flag) when the backend changes.
  for (;;) {
    terminal.set_type(settings->backend);
    auto demo = build_demo(settings);
    terminal.set_title("tui++ Button demo - " + settings->backend);
    terminal.run_event_loop();

    if (not settings->requested_backend) {
      break;
    }
    MenuSelectionManager::single->clear_selected_path();
    demo.frame->set_visible(false);
    demo.frame.reset();
    demo.laf_group.reset();
    settings->backend = std::move(*settings->requested_backend);
    settings->requested_backend.reset();
  }
}
