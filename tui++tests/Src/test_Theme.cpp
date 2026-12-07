// The theme files: the `Scope { Key = Value }` parser and the scoped lookup a
// component subtree resolves through its Theme.Scope.

#include <tui++/ComboPopup.h>
#include <tui++/Font.h>
#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/Screen.h>
#include <tui++/Shadow.h>
#include <tui++/TextField.h>
#include <tui++/Theme.h>
#include <tui++/border/LineBorder.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextTheme.h>

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

using namespace tui;

namespace {

void test_parse_typed_values() {
  auto theme = std::make_shared<TextTheme>();
  theme->load_text(R"(
# a comment
Button {
    BackgroundColor = #102030
    margin = 1 2 3 4
    Shadow = #000000 0.25 3 2 1
    Border = line DOUBLE #445566
}
DefaultFont = "DejaVu Sans Mono" 18 BOLD
)");

  assert((theme->get<std::optional<Color>>("Button.BackgroundColor") == Color { 0x10, 0x20, 0x30 }));
  assert((theme->get<Insets>("Button.margin") == Insets { 1, 2, 3, 4 }));
  auto shadow = theme->get<std::optional<Shadow>>("Button.Shadow");
  assert(shadow);
  assert(shadow->opacity == 0.25);
  assert(shadow->offset == (Point { 3, 2 }));
  assert(shadow->spread == 1);
  auto border = theme->get_border("Button.Border");
  assert(border);
  auto line = std::dynamic_pointer_cast<LineBorder>(border);
  assert(line and line->get_stroke() == Stroke::DOUBLE);
  auto font = theme->get<Font>("DefaultFont");
  assert(font.get_family() == "DejaVu Sans Mono");
  assert(font.get_size() == 18);
  assert(font.get_style() == Font::BOLD);
}

void test_scoped_lookup() {
  auto laf = screen.get_look_and_feel();
  laf->load_theme({});
  laf->get_theme()->load_text(R"(
ComboPopup {
    BackgroundColor = #010203
}
ComboBox {
    ComboPopup {
        BackgroundColor = #040506
        List {
            SelectionBackground = #070809
        }
    }
}
)");

  auto popup = make_component<ComboPopup>();
  // The popup's own scope replaces the key's component prefix.
  assert((laf::LookAndFeel::get<std::optional<Color>>(popup.get(), "ComboPopup.BackgroundColor") == Color { 4, 5, 6 }));
  // The list resolves through the popup's scope, the nearest ancestor.
  auto list = popup->get_list();
  assert((laf::LookAndFeel::get<Color>(list.get(), "List.SelectionBackground", BLACK_COLOR) == Color { 7, 8, 9 }));
  // The unscoped ComboPopup block is shadowed by the nested one.
  assert((laf->get_theme()->get<std::optional<Color>>("ComboPopup.BackgroundColor") == Color { 1, 2, 3 }));

  // A fresh built-in theme: the flat defaults are back and no scoped key
  // remains.
  laf->load_theme({});
  assert(laf::LookAndFeel::get<std::optional<Color>>("ComboPopup.BackgroundColor").has_value());
  assert(laf::LookAndFeel::find_scoped_key(popup.get(), "ComboPopup.BackgroundColor").empty());
}

std::string find_theme_file(std::string const &name) {
  // The example themes sit at .tui/laf/text above the build directory; the
  // test walks up the way the demo resolves them.
  for (auto dir = std::filesystem::current_path();;) {
    auto candidate = dir / ".tui" / "laf" / "text" / (name + ".tui");
    if (std::filesystem::is_regular_file(candidate)) {
      return candidate.string();
    }
    if (not dir.has_parent_path() or dir == dir.parent_path()) {
      break;
    }
    dir = dir.parent_path();
  }
  return { };
}

void test_example_theme_file() {
  auto path = find_theme_file("default");
  assert(not path.empty());

  auto theme = std::make_shared<TextTheme>();
  assert(theme->load_file(path));
  assert((theme->get<std::optional<Color>>("Button.BackgroundColor") == Color { 0xC0, 0xC0, 0xC0 }));
  assert((theme->get<std::optional<Color>>("TextArea.BackgroundColor") == Color { 0x0C, 0x0C, 0x10 }));
  assert(theme->get<int>("MarkdownView.MaxImageHeight") == 20);
  assert(theme->get<bool>("Shadow.Enabled"));
  assert(theme->get<bool>("Table.ShowVerticalLines"));
  assert(theme->get_border("PopupMenu.Border"));
  assert(theme->contains("ComboBox.ComboPopup.List.SelectionBackground"));
}

void test_theme_switch() {
  // The live switch the demo performs: load_theme installs a fresh theme and
  // update_ui reinstalls the values a component took from the old one.
  auto dark = find_theme_file("dark");
  assert(not dark.empty());

  auto laf = screen.get_look_and_feel();
  assert(laf->load_theme({ }));
  auto field = make_component<TextField>();
  auto light_background = field->get_background_color();
  assert(light_background.has_value());

  assert(laf->load_theme(dark));
  std::shared_ptr<Component> component = field;
  component->update_ui();
  assert((field->get_background_color() == Color { 0x18, 0x18, 0x18 }));

  assert(laf->load_theme({ }));
  component->update_ui();
  assert(field->get_background_color() == light_background);
}

}

void test_Theme() {
  terminal.set_type("text");
  test_parse_typed_values();
  test_scoped_lookup();
  test_example_theme_file();
  test_theme_switch();
  std::fprintf(stderr, "test_Theme: ok\n");
}
