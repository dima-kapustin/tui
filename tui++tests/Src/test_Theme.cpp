// The theme files: the `Scope { Key: Value }` parser and the scoped lookup a
// component subtree resolves through its Theme.Scope.

#include <tui++/ComboBoxPopup.h>
#include <tui++/Font.h>
#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/Shadow.h>
#include <tui++/Table.h>
#include <tui++/TextField.h>
#include <tui++/Theme.h>
#include <tui++/border/LineBorder.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/sixel/SixelTheme.h>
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
    BackgroundColor: #102030
    Margin {
        Top: 1
        Left: 2
        Bottom: 3
        Right: 4
    }
    Shadow {
        Color: #000000
        Opacity: 0.25
        Offset {
            X: 3
            Y: 2
        }
        Spread: 1
    }
    Border {
        Stroke: DOUBLE
        Color: #445566
    }
}
Font {
    Family: "DejaVu Sans Mono"
    Size: 18
    Style: BOLD
}
)");

  assert((theme->get<std::optional<Color>>("Button.BackgroundColor") == Color { 0x10, 0x20, 0x30 }));
  assert((theme->get<Insets>("Button.Margin") == Insets { 1, 2, 3, 4 }));
  auto shadow = theme->get<std::optional<Shadow>>("Button.Shadow");
  assert(shadow);
  assert(shadow->opacity == 0.25);
  assert(shadow->offset == (Point { 3, 2 }));
  assert(shadow->spread == 1);
  auto border = theme->get_border("Button.Border");
  assert(border);
  auto line = std::dynamic_pointer_cast<LineBorder>(border);
  assert(line and line->get_stroke() == Stroke::DOUBLE);
  assert(line->get_line_color() and *line->get_line_color() == (Color { 0x44, 0x55, 0x66 }));
  auto font = theme->get<Font>("Font");
  assert(font.get_family() == "DejaVu Sans Mono");
  assert(font.get_size() == 18);
  assert(font.get_style() == Font::BOLD);
}

void test_scoped_lookup() {
  auto laf = screen.get_look_and_feel();
  laf->load_theme({});
  laf->get_theme()->load_text(R"(
Popup {
    BackgroundColor: #010203
}
ComboBox {
    Popup {
        BackgroundColor: #040506
    }
}
PanelScope {
    List {
        SelectionBackgroundColor: #070809
    }
}
)");

  auto popup = make_component<ComboBox::Popup>();
  // The popup's own scope replaces the key's component prefix.
  assert((laf::LookAndFeel::get<std::optional<Color>>(popup.get(), "Popup.BackgroundColor") == Color { 4, 5, 6 }));
  // The unscoped Popup block is shadowed by the nested one.
  assert((laf->get_theme()->get<std::optional<Color>>("Popup.BackgroundColor") == Color { 1, 2, 3 }));

  // A container's scope nests the keys of the components inside it.
  auto panel = make_component<Panel>();
  panel->set_client_property(laf::LookAndFeel::SCOPE_PROPERTY, std::string("PanelScope"));
  auto list = make_component<List>();
  panel->add(list);
  assert((laf::LookAndFeel::get<Color>(list.get(), "List.SelectionBackgroundColor", BLACK_COLOR) == Color { 7, 8, 9 }));

  // A fresh built-in theme: the flat defaults are back and no scoped key
  // remains.
  laf->load_theme({ });
  assert(laf::LookAndFeel::get<std::optional<Color>>("Popup.BackgroundColor").has_value());
  assert(laf::LookAndFeel::find_scoped_key(popup.get(), "Popup.BackgroundColor").empty());
}

std::string find_theme_file(std::string const &name, std::string const &backend = "text") {
  // The example themes sit at .tui/laf/<backend> above the build directory;
  // the test walks up the way the demo resolves them.
  for (auto dir = std::filesystem::current_path();;) {
    auto candidate = dir / ".tui" / "laf" / backend / (name + ".tui");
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

void test_panel_foreground() {
  auto laf = screen.get_look_and_feel();
  laf->load_theme({ });

  // A panel has no face of its own, but the labels a program paints on it
  // inherit its foreground: without one they kept the terminal's default
  // color and were unreadable on a light face.
  auto panel = make_component<Panel>();
  assert(panel->get_foreground_color() == BLACK_COLOR);
  assert(not panel->get_background_color().has_value());
}

void test_nested_markdown_table() {
  auto laf = screen.get_look_and_feel();
  laf->load_theme({ });
  laf->get_theme()->load_text(R"(
MarkdownView {
    Table {
        SelectionBackgroundColor: #0a0b0c
    }
}
)");

  // A markdown view scopes its own theme block, so the tables it embeds
  // resolve through the view; a standalone table keeps the flat keys.
  auto view = make_component<Panel>();
  view->set_client_property(laf::LookAndFeel::SCOPE_PROPERTY, std::string("MarkdownView"));
  auto table = make_component<Table>();
  view->add(table);
  assert((laf::LookAndFeel::get<Color>(table.get(), "Table.SelectionBackgroundColor", BLACK_COLOR) == Color { 10, 11, 12 }));

  auto standalone = make_component<Table>();
  auto flat = laf->get_theme()->get<std::optional<Color>>("Table.SelectionBackgroundColor");
  assert(flat);
  assert((laf::LookAndFeel::get<Color>(standalone.get(), "Table.SelectionBackgroundColor", BLACK_COLOR) == *flat));
}

void test_inheritance() {
  auto theme = std::make_shared<TextTheme>();
  theme->load_text(R"(
Button {
    BackgroundColor: #101010
    ForegroundColor: #202020
    Margin {
        Top: 1
        Left: 2
        Bottom: 3
        Right: 4
    }
    Shadow {
        Color: #000000
        Opacity: 0.5
        Offset {
            X: 2
            Y: 1
        }
        Spread: 0
    }
}
DropDownButton: Button {
    BackgroundColor: #303030
}
ComboBox {
    Button {
        BackgroundColor: #404040
    }
    DropDownButton: Button {
        ForegroundColor: #505050
    }
}
Base {
    BackgroundColor: #606060
    ForegroundColor: #707070
    Border {
        Stroke: DOUBLE
        Color: #808080
    }
}
Derived: Base {
    BackgroundColor: none
    Border: none
}
CycleA: CycleB {
    Value: 1
}
CycleB: CycleA {
    Value: 2
}
)");

  // The derived block keeps what it sets and takes every other property from
  // its base, structured fields included.
  assert((theme->get<std::optional<Color>>("DropDownButton.BackgroundColor") == Color { 0x30, 0x30, 0x30 }));
  assert((theme->get<std::optional<Color>>("DropDownButton.ForegroundColor") == Color { 0x20, 0x20, 0x20 }));
  assert((theme->get<Insets>("DropDownButton.Margin") == Insets { 1, 2, 3, 4 }));
  auto shadow = theme->get<std::optional<Shadow>>("DropDownButton.Shadow");
  assert(shadow and shadow->opacity == 0.5 and shadow->offset == (Point { 2, 1 }));

  // A nested block inherits its same-named sibling in the parent scope first.
  assert((theme->get<std::optional<Color>>("ComboBox.DropDownButton.BackgroundColor") == Color { 0x40, 0x40, 0x40 }));
  assert((theme->get<std::optional<Color>>("ComboBox.DropDownButton.ForegroundColor") == Color { 0x50, 0x50, 0x50 }));

  // `none` clears an inherited scalar and a whole inherited block.
  assert(not theme->get<std::optional<Color>>("Derived.BackgroundColor"));
  assert((theme->get<std::optional<Color>>("Derived.ForegroundColor") == Color { 0x70, 0x70, 0x70 }));
  assert(not theme->get_border("Derived.Border"));
  assert(not theme->contains("Derived.BackgroundColor"));

  // An inheritance cycle leaves both blocks as they are rather than recursing.
  assert(theme->get<int>("CycleA.Value", 0) == 1);
  assert(theme->get<int>("CycleB.Value", 0) == 2);
}

void test_declarations() {
  auto theme = std::make_shared<TextTheme>();
  theme->load_text(R"(
MyFont: Font {
    Family: "DejaVu Sans Mono"
    Size: 18
    Style: BOLD
}
MyShadow: Shadow {
    Color: #010203
    Opacity: 0.25
    Offset {
        X: 3
        Y: 2
    }
    Spread: 1
}
MyBorder: Border {
    Stroke: DOUBLE
    Color: #445566
}
MyMargin: Margin {
    Top: 1
    Left: 2
    Bottom: 3
    Right: 4
}
MyColor: Color #0a0b0c
Button {
    BackgroundColor: MyColor
    Margin: MyMargin
    Border: MyBorder
    Shadow: MyShadow
}
TextArea {
    Font: MyFont
}
)");

  assert((theme->get<std::optional<Color>>("Button.BackgroundColor") == Color { 0x0a, 0x0b, 0x0c }));
  assert((theme->get<Insets>("Button.Margin") == Insets { 1, 2, 3, 4 }));
  auto border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("Button.Border"));
  assert(border and border->get_stroke() == Stroke::DOUBLE);
  assert(border->get_line_color() and *border->get_line_color() == (Color { 0x44, 0x55, 0x66 }));
  auto shadow = theme->get<std::optional<Shadow>>("Button.Shadow");
  assert(shadow and shadow->color == (Color { 1, 2, 3 }));
  assert(shadow->opacity == 0.25 and shadow->spread == 1);
  auto font = theme->get<Font>("TextArea.Font");
  assert(font.get_family() == "DejaVu Sans Mono");
  assert(font.get_size() == 18);
  assert(font.get_style() == Font::BOLD);
}

void test_stroke_none() {
  auto theme = std::make_shared<TextTheme>();
  theme->load_text(R"(
Button {
    Border {
        Stroke: NONE
        Color: #000000
    }
}
Panel {
    Border {
        Stroke: LIGHT
        Color: #123456
    }
}
)");

  // A block that turns its stroke off defines no border; the color beside it
  // does not bring the line back.
  assert(not theme->get_border("Button.Border"));
  auto border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("Panel.Border"));
  assert(border and border->get_stroke() == Stroke::LIGHT);
}

void test_example_theme_file() {
  auto path = find_theme_file("default");
  assert(not path.empty());

  auto theme = std::make_shared<TextTheme>();
  assert(theme->load_file(path));
  assert((theme->get<std::optional<Color>>("Button.BackgroundColor") == Color { 0xC0, 0xC0, 0xC0 }));
  assert((theme->get<std::optional<Color>>("TextArea.BackgroundColor") == Color { 0x0C, 0x0C, 0x10 }));
  assert(theme->get<int>("MarkdownView.Image.MaxHeight") == 20);
  assert(theme->get<bool>("Shadow.Enabled"));
  assert(theme->get<bool>("Table.ShowVerticalLines"));
  assert(not theme->get<bool>("Table.ShowHorizontalLines"));
  auto quote_bar = std::dynamic_pointer_cast<LineBorder>(theme->get_border("MarkdownView.QuoteBar"));
  assert(quote_bar and quote_bar->get_stroke() == Stroke::HEAVY);
  assert(theme->get_border("MarkdownView.Image.Border"));
  assert(theme->get_border("Table.Grid.Vertical"));
  assert(theme->get_border("Table.Grid.Horizontal"));
  // DropDownButton inherits Button's properties it does not set itself.
  assert((theme->get<Insets>("DropDownButton.Margin") == Insets { 0, 1, 0, 1 }));
  assert(theme->get<std::optional<Shadow>>("DropDownButton.Shadow"));
  assert(theme->get_border("PopupMenu.Border"));
  auto popup_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("ComboBox.Popup.Border"));
  assert(popup_border and popup_border->get_stroke() == Stroke::LIGHT);
  assert(theme->get<Font>("Font").get_family() == "Monospaced");
  assert(theme->get<Font>("Font").get_size() == 16);
  assert(theme->get<std::optional<Shadow>>("Button.Shadow"));
  assert((theme->get<Insets>("MenuItem.Margin") == Insets { 0, 1, 0, 1 }));
  assert(theme->contains("ComboBox.Popup.BackgroundColor"));
  // The example does not reach into the dropdown's List child: the combo's
  // Popup block and the flat List block are enough.
  assert(not theme->contains("ComboBox.Popup.List.SelectionBackgroundColor"));
  assert(theme->contains("MarkdownView.Table.SelectionBackgroundColor"));
  assert(theme->get<Font>("MarkdownView.Heading1.Font").get_style() == Font::BOLD);
  assert((theme->get<std::string>("MarkdownView.Heading1.Underline") == "DOUBLE"));
  assert(theme->get<bool>("MarkdownView.Heading1.Caps"));
  assert(theme->get<Font>("MarkdownView.Heading6.Font").get_style() == Font::ITALIC);
  assert((theme->get<std::optional<Color>>("MarkdownView.Heading1.ForegroundColor") == Color { 0x00, 0x00, 0x80 }));
  assert((theme->get<std::optional<Color>>("MarkdownView.Heading3.ForegroundColor") == Color { 0x00, 0x00, 0xC0 }));
}

void test_example_sixel_theme_file() {
  // The sixel themes sit next to the text ones; the test only checks them
  // when the source tree is found.
  for (auto &&name : { "default", "dark" }) {
    auto path = find_theme_file(name, "sixel");
    if (path.empty()) {
      continue;
    }

    auto theme = std::make_shared<SixelTheme>();
    assert(theme->load_file(path));
    assert(theme->get<Font>("Font").get_size() == 16);
    // The pixel metrics replace the text theme's cell counts.
    assert((theme->get<Insets>("MenuItem.Margin") == Insets { 2, 16, 2, 16 }));
    assert(theme->get<int>("TextAntialiasing") == 16);
    assert(theme->get<std::optional<Shadow>>("Button.Shadow"));
    assert(theme->get<int>("MarkdownView.Heading1.Font.Size") == 32);
    assert(theme->get<Font>("MarkdownView.Heading1.Font").get_size() == 32);
    auto quote_bar = std::dynamic_pointer_cast<LineBorder>(theme->get_border("MarkdownView.QuoteBar"));
    assert(quote_bar and quote_bar->get_stroke() == Stroke::LIGHT);
    assert(theme->get<std::optional<Shadow>>("ComboBox.Popup.Shadow"));
    assert(theme->get<std::optional<Color>>("MarkdownView.Heading1.ForegroundColor"));
    // `none` clears a color the text theme set.
    assert(not theme->get<std::optional<Color>>("Button.FocusBackgroundColor").has_value());
  }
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
  test_panel_foreground();
  test_nested_markdown_table();
  test_inheritance();
  test_declarations();
  test_stroke_none();
  test_example_theme_file();
  test_example_sixel_theme_file();
  test_theme_switch();
  std::fprintf(stderr, "test_Theme: ok\n");
}
