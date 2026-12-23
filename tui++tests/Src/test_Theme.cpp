// The theme files: the `Scope { Key: Value }` parser and the scoped lookup a
// component subtree resolves through its Theme.Scope.

#include <tui++/ComboBoxPopup.h>
#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/ComboBox.h>
#include <tui++/Dialog.h>
#include <tui++/Font.h>
#include <tui++/Frame.h>
#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>
#include <tui++/Shadow.h>
#include <tui++/Switch.h>
#include <tui++/Table.h>
#include <tui++/TextArea.h>
#include <tui++/TextField.h>
#include <tui++/Theme.h>
#include <tui++/ToggleButton.h>
#include <tui++/ToolTipManager.h>
#include <tui++/border/BevelBorder.h>
#include <tui++/border/EtchedBorder.h>
#include <tui++/border/LineBorder.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/SyntaxStyle.h>
#include <tui++/lookandfeel/sixel/SixelLookAndFeel.h>

#include <tui++/MenuSelectionManager.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/sixel/SixelTheme.h>
#include <tui++/terminal/text/TextTheme.h>

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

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
  assert(laf::LookAndFeel::get<std::optional<Color>>("MenuItem.DisabledForegroundColor").has_value());
  assert(laf::LookAndFeel::find_scoped_key(popup.get(), "Popup.BackgroundColor").empty());

  // A component's scope reaches its syntax palette: the key is spelled once
  // (Syntax.<kind>.*) and the scope picks the component's block.
  auto area = make_component<TextArea>();
  area->set_client_property(laf::LookAndFeel::SCOPE_PROPERTY, std::string("TextArea"));
  assert((laf::LookAndFeel::get<Color>(area.get(), "Syntax.String.ForegroundColor", BLACK_COLOR) == Color { 0xCE, 0x91, 0x78 }));
  assert((laf::get_syntax_style(area.get(), syntax::TokenKind::COMMENT).attributes & Attribute::ITALIC));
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

void test_border_types() {
  auto theme = std::make_shared<TextTheme>();
  theme->load_text(R"(
Thin: LineBorder {
    Stroke: DOUBLE
    Color: #112233
}
Raised: BevelBorder {
    BevelType: RAISED
    HighlightColor: #ffffff
    ShadowColor: #808080
}
Sunken: EtchedBorder {
    EtchType: LOWERED
    HighlightColor: #ffffff
    ShadowColor: #000000
}
Alias: Thin {
    Stroke: DASHED
}
Button {
    Border: Raised
}
Panel {
    Border: Sunken
}
Frame {
    Border: Thin
}
Dialog {
    Border: Alias
}
ToolTip {
    Border: BevelBorder {
        BevelType: LOWERED
    }
}
ComboBox {
    Border: Thin {
        Stroke: HEAVY
    }
}
)");

  // A declaration names its class in the header; a reference composes it.
  assert(std::dynamic_pointer_cast<BevelBorder>(theme->get_border("Button.Border")));
  assert(std::dynamic_pointer_cast<EtchedBorder>(theme->get_border("Panel.Border")));
  auto thin = std::dynamic_pointer_cast<LineBorder>(theme->get_border("Frame.Border"));
  assert(thin and thin->get_stroke() == Stroke::DOUBLE);
  assert(thin->get_line_color() and *thin->get_line_color() == (Color { 0x11, 0x22, 0x33 }));

  // An alias copies the class and the fields; its own fields override.
  auto alias = std::dynamic_pointer_cast<LineBorder>(theme->get_border("Dialog.Border"));
  assert(alias and alias->get_stroke() == Stroke::DASHED);
  assert(alias->get_line_color() and *alias->get_line_color() == (Color { 0x11, 0x22, 0x33 }));

  // An inline block names its class in the header.
  assert(std::dynamic_pointer_cast<BevelBorder>(theme->get_border("ToolTip.Border")));

  // A block may inherit a named border and override one field.
  auto overridden = std::dynamic_pointer_cast<LineBorder>(theme->get_border("ComboBox.Border"));
  assert(overridden and overridden->get_stroke() == Stroke::HEAVY);
  assert(overridden->get_line_color() and *overridden->get_line_color() == (Color { 0x11, 0x22, 0x33 }));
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

void test_root_pane_chrome_defaults() {
  // A bare built-in theme still carries every chrome key, so RootPaneUI never
  // falls back to a hardcoded glyph or color.
  auto laf = screen.get_look_and_feel();
  assert(laf->load_theme({ }));
  assert((laf::LookAndFeel::get<std::string>("RootPane.Close.Glyph") == "[×]"));
  assert((laf::LookAndFeel::get<std::string>("RootPane.Maximize.Glyph") == "[↑]"));
  assert((laf::LookAndFeel::get<std::string>("RootPane.Maximize.RestoreGlyph") == "[↓]"));
  assert((laf::LookAndFeel::get<std::string>("RootPane.Grip.Glyph") == "┘"));
  assert(laf::LookAndFeel::get<int>("RootPane.Title.Height") == 1);
  assert((laf::LookAndFeel::get<std::string>("RootPane.Title.Alignment") == "CENTER"));
  assert((laf::LookAndFeel::get<std::string>("RootPane.Title.Padding") == "NARROW"));
  assert((laf::LookAndFeel::get<std::string>("RootPane.Control.Padding") == "NONE"));
  assert((laf::LookAndFeel::get<std::string>("RootPane.Control.Gap") == "NONE"));
  assert(not laf::LookAndFeel::get<bool>("RootPane.Title.Fill"));
  assert((laf::LookAndFeel::get<std::optional<Color>>("RootPane.Title.BackgroundColor") == Color { 0x02, 0x3E, 0x8A }));
  assert((laf::LookAndFeel::get<std::optional<Color>>("RootPane.Title.ForegroundColor") == Color { 0xE8, 0xF1, 0xF8 }));
  assert((laf::LookAndFeel::get<std::optional<Color>>("MenuItem.AcceleratorForegroundColor") == Color { 0x90, 0xE0, 0xEF }));
  assert(not laf::LookAndFeel::get<std::optional<Color>>("RootPane.Close.BackgroundColor"));
  assert(not laf::LookAndFeel::get<std::optional<Color>>("RootPane.Close.ForegroundColor"));
  assert(not laf::LookAndFeel::get<std::optional<Color>>("RootPane.Grip.ForegroundColor"));
  // The embed block's caption and box carry their own defaults too.
  assert(laf::LookAndFeel::get_border("EmbedView.Border"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("EmbedView.Caption.ForegroundColor"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("EmbedView.Caption.BackgroundColor"));
  assert((laf::LookAndFeel::get<std::string>("EmbedView.MaximizeGlyph") == "[↑]"));
  assert((laf::LookAndFeel::get<std::string>("EmbedView.RestoreGlyph") == "[↓]"));
}

void test_example_theme_file() {
  auto path = find_theme_file("light");
  assert(not path.empty());

  auto theme = std::make_shared<TextTheme>();
  assert(theme->load_file(path));
  assert((theme->get<std::optional<Color>>("Button.BackgroundColor") == Color { 0x40, 0x78, 0xF2 }));
  assert((theme->get<std::optional<Color>>("TextField.PlaceholderColor") == Color { 0x6B, 0x6B, 0x6B }));
  assert((theme->get<std::optional<Color>>("TextArea.BackgroundColor") == Color { 0xF5, 0xF5, 0xF5 }));
  assert(theme->get<int>("MarkdownView.Image.MaxHeight") == 20);
  assert(theme->get<std::string>("TextImage.Glyphs") == "SAFE");
  assert(theme->get<bool>("Shadow.Enabled"));
  assert(not theme->get<bool>("Table.ShowVerticalLines"));
  assert(theme->get<bool>("Table.ShowHorizontalLines"));
  auto quote_bar = std::dynamic_pointer_cast<LineBorder>(theme->get_border("MarkdownView.QuoteBar"));
  assert(quote_bar and quote_bar->get_stroke() == Stroke::HEAVY);
  assert(theme->get_border("MarkdownView.Image.Border"));
  assert(theme->get_border("Table.Grid.Vertical"));
  assert(theme->get_border("Table.Grid.Horizontal"));
  assert((theme->get<std::optional<Color>>("SplitPane.BackgroundColor") == Color { 0xFA, 0xFA, 0xFA }));
  assert(theme->get<std::optional<Color>>("SplitPane.ForegroundColor"));
  assert(theme->get_border("SplitPane.Divider"));
  // DropDownButton inherits Button's properties it does not set itself.
  assert((theme->get<Insets>("DropDownButton.Margin") == Insets { 0, 1, 0, 1 }));
  // The standard dialog buttons are spaced by a unit-less theme value; the
  // button shadows are off by default while the floating windows keep theirs.
  assert((theme->get<std::string>("Dialog.ButtonGap") == "WIDE"));
  assert(theme->get<std::optional<Color>>("Window.FlashColor"));
  assert(theme->get<std::optional<Color>>("Dialog.FlashColor"));
  assert(theme->get<std::optional<Color>>("Dialog.FlashColor") != theme->get<std::optional<Color>>("Window.FlashColor"));
  assert(theme->get<double>("Window.FlashOpacity") == 0.35);
  assert(theme->get<int>("Window.FlashPeriod") == 100);
  assert(theme->get<int>("Window.FlashPulses") == 2);
  assert(not theme->get<std::optional<Shadow>>("DropDownButton.Shadow"));
  assert(theme->get_border("PopupMenu.Border"));
  assert(theme->get_border("ToolTip.Border"));
  assert((theme->get<Insets>("ToolTip.Margin") == Insets { 0, 1, 0, 1 }));
  assert((theme->get<std::optional<Color>>("ToolTip.BackgroundColor") == Color { 0x2E, 0x2E, 0x2E }));
  assert((theme->get<std::optional<Color>>("Frame.BackgroundColor") == Color { 0xFA, 0xFA, 0xFA }));
  assert((theme->get<std::optional<Color>>("StatusBar.BackgroundColor") == Color { 0xF0, 0xF0, 0xF0 }));
  assert((theme->get<std::optional<Color>>("StatusBar.ForegroundColor") == Color { 0x2E, 0x2E, 0x2E }));
  assert((theme->get<std::optional<Color>>("StatusBar.InfoForegroundColor") == Color { 0x01, 0x84, 0xBC }));
  assert((theme->get<std::optional<Color>>("StatusBar.WarnForegroundColor") == Color { 0x8A, 0x5A, 0x00 }));
  assert((theme->get<std::optional<Color>>("StatusBar.ErrorForegroundColor") == Color { 0xE4, 0x56, 0x49 }));
  auto frame_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("Frame.Border"));
  assert(frame_border and frame_border->get_stroke() == Stroke::DOUBLE);
  // The window chrome keys: the title strip, the controls and the grip are
  // all theme data, including their glyph strings.
  assert(theme->get<int>("RootPane.Title.Height") == 1);
  assert((theme->get<std::string>("RootPane.Title.Alignment") == "LEFT"));
  // The title strip shares the border's top row: with Fill on it paints over
  // the frame's DOUBLE top edge, so the text theme leaves the strip unfilled.
  assert(not theme->get<bool>("RootPane.Title.Fill"));
  assert((theme->get<std::optional<Color>>("RootPane.Title.BackgroundColor") == Color { 0xF0, 0xF0, 0xF0 }));
  assert((theme->get<std::string>("RootPane.Control.Padding") == "NONE"));
  assert((theme->get<std::string>("RootPane.Close.Glyph") == "[×]"));
  assert((theme->get<std::string>("RootPane.Maximize.Glyph") == "[↑]"));
  assert((theme->get<std::string>("RootPane.Maximize.RestoreGlyph") == "[↓]"));
  assert((theme->get<std::string>("RootPane.Grip.Glyph") == "┘"));
  assert((theme->get<std::optional<Color>>("MenuItem.AcceleratorForegroundColor") == Color { 0x6B, 0x6B, 0x6B }));
  assert(not theme->get_border("MenuBar.Border"));
  assert(not theme->get_border("MenuItem.Border"));
  assert((theme->get<Insets>("PopupMenuSeparator.Margin") == Insets { 0, 1, 0, 1 }));
  assert(not theme->get<std::optional<Shadow>>("ToolTip.Shadow"));
  auto popup_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("ComboBox.Popup.Border"));
  assert(popup_border and popup_border->get_stroke() == Stroke::LIGHT);
  assert(theme->get<Font>("Font").get_family() == "Monospaced");
  assert(theme->get<Font>("Font").get_size() == 16);
  assert(not theme->get<std::optional<Shadow>>("Button.Shadow"));
  assert((theme->get<Insets>("MenuItem.Margin") == Insets { 0, 1, 0, 1 }));
  assert(theme->contains("ComboBox.Popup.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("Slider.TrackColor"));
  assert(theme->get<std::optional<Color>>("Slider.ThumbColor"));
  assert(theme->get<std::optional<Color>>("LevelBar.TrackColor"));
  assert((theme->get<std::optional<Color>>("LevelBar.LevelColor") == Color { 0x40, 0x78, 0xF2 }));
  assert(theme->get<std::optional<Color>>("ProgressBar.TrackColor"));
  assert((theme->get<std::optional<Color>>("ProgressBar.FillColor") == Color { 0x40, 0x78, 0xF2 }));
  assert(theme->get<std::optional<Color>>("ProgressBar.TextColor"));
  assert(theme->get<std::optional<Color>>("ProgressBar.FilledTextColor"));
  assert((theme->get<std::optional<Color>>("TabbedPane.BackgroundColor") == Color { 0xFA, 0xFA, 0xFA }));
  assert(theme->get<std::optional<Color>>("TabbedPane.ForegroundColor"));
  assert(theme->get<std::optional<Color>>("TabbedPane.Tab.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("TabbedPane.Tab.ForegroundColor"));
  assert(theme->get<std::optional<Color>>("TabbedPane.Tab.SelectedBackgroundColor"));
  assert(theme->get<std::optional<Color>>("TabbedPane.Tab.SelectedForegroundColor"));
  assert(theme->get<std::optional<Color>>("TabbedPane.Tab.DisabledForegroundColor"));
  assert((theme->get<std::string>("TabbedPane.Tab.Alignment") == "CENTER"));
  assert((theme->get<Insets>("TabbedPane.Tab.Margin") == Insets { 0, 1, 0, 1 }));
  assert(theme->get<std::optional<Color>>("SignalWave.BackgroundColor"));
  assert((theme->get<std::optional<Color>>("SignalWave.ActiveColor") == Color { 0x40, 0x78, 0xF2 }));
  assert(theme->get<std::optional<Color>>("SignalWave.MutedColor"));
  assert(theme->get<std::optional<Color>>("SignalWave.IdleColor"));
  assert(theme->get<int>("SignalWave.Height") == 5);
  assert(theme->get<int>("SignalWave.ScrollSpeed") == 8);
  assert((theme->get<std::string>("SignalWave.Style") == "BRAILLE"));
  assert(theme->get<std::optional<Color>>("GraphView.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.EllipsisColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Node.BorderColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Node.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Node.ForegroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Cluster.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Cluster.BorderColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Cluster.ForegroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Edge.Color"));
  assert(theme->get<std::optional<Color>>("GraphView.Edge.OverlapColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Edge.LabelBackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Hover.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Hover.BorderColor"));
  assert(theme->get<std::optional<Color>>("GraphView.SelectionBackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.SelectionForegroundColor"));
  assert((theme->get<std::string>("GraphView.Highlight.Node.BorderStroke") == "DOUBLE"));
  assert((theme->get<std::string>("GraphView.Highlight.Edge.Stroke") == "HEAVY"));
  assert(theme->get<std::optional<Color>>("GraphView.Highlight.Node.BorderColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Highlight.Node.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Highlight.Node.ForegroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Highlight.Edge.Color"));
  assert(theme->get<std::optional<Color>>("GraphView.Highlight.Edge.LabelBackgroundColor"));
  assert(theme->get<std::optional<Color>>("GraphView.Highlight.Edge.LabelForegroundColor"));
  assert(not theme->get<bool>("GraphView.Highlight.DimUnhighlighted"));
  assert(theme->get<std::optional<Color>>("GraphView.Highlight.DimColor"));
  assert(theme->get<std::optional<Color>>("GraphView.PaletteColor1"));
  assert(theme->get<std::optional<Color>>("GraphView.PaletteColor8"));
  assert(theme->get<std::optional<Color>>("DiagramView.Box.BorderColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.Line.Color"));
  assert(theme->get<std::optional<Color>>("DiagramView.Grid.Color"));
  assert(theme->get<std::optional<Color>>("DiagramView.Axis.Color"));
  assert(theme->get<std::optional<Color>>("DiagramView.Pie.BorderColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.Frame.BorderColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.Frame.TitleBackgroundColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.Lifeline.Color"));
  assert(theme->get<std::optional<Color>>("DiagramView.Note.BorderColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.Note.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.Activation.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.Bar.Color"));
  assert(theme->get<std::optional<Color>>("DiagramView.Bar.SecondaryColor"));
  assert(theme->get<std::optional<Color>>("DiagramView.PaletteColor1"));
  assert(theme->get<std::optional<Color>>("DiagramView.PaletteColor8"));
  assert(theme->get_border("EmbedView.Border"));
  assert(theme->get<std::optional<Color>>("EmbedView.Caption.ForegroundColor"));
  assert(theme->get<std::optional<Color>>("EmbedView.Caption.BackgroundColor"));
  assert((theme->get<std::string>("EmbedView.MaximizeGlyph") == "[↑]"));
  assert((theme->get<std::string>("EmbedView.RestoreGlyph") == "[↓]"));
  assert(theme->get<std::optional<Color>>("Viewport.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("Table.AlternateRowBackgroundColor"));
  auto split_pane_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("SplitPane.Pane.Border"));
  assert(split_pane_border and not split_pane_border->get_background_color());
  assert((theme->get<std::string>("SplitPane.Pane.TitleAlignment") == "LEFT"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.TitleForegroundColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedTitleForegroundColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.TitleBackgroundColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedTitleBackgroundColor"));
  assert(theme->get<std::optional<Color>>("ColorChooser.BackgroundColor"));
  assert(theme->get<std::optional<Color>>("ColorChooser.ForegroundColor"));
  assert(theme->get_border("ColorChooser.Border"));
  // The example does not reach into the dropdown's List child: the combo's
  // Popup block and the flat List block are enough.
  assert(not theme->contains("ComboBox.Popup.List.SelectionBackgroundColor"));
  assert(theme->contains("MarkdownView.Table.SelectionBackgroundColor"));
  assert(theme->get<Font>("MarkdownView.Heading1.Font").get_style() == Font::BOLD);
  assert((theme->get<std::string>("MarkdownView.Heading1.Underline") == "DOUBLE"));
  assert(theme->get<bool>("MarkdownView.Heading1.Caps"));
  assert(theme->get<Font>("MarkdownView.Heading6.Font").get_style() == Font::ITALIC);
  assert((theme->get<std::optional<Color>>("MarkdownView.Heading1.ForegroundColor") == Color { 0x40, 0x78, 0xF2 }));
  assert((theme->get<std::optional<Color>>("MarkdownView.Heading3.ForegroundColor") == Color { 0x01, 0x84, 0xBC }));
  assert((theme->get<std::optional<Color>>("MarkdownView.QuoteBackgroundColor") == Color { 0xF0, 0xF0, 0xF0 }));
  assert((theme->get<Insets>("MarkdownView.QuotePadding") == Insets { 0, 1, 0, 1 }));
  assert(theme->get<int>("MarkdownView.ContentWidth") == 0);
  assert((theme->get<std::string>("MarkdownView.ContentAlignment") == "LEFT"));
  assert(theme->get<int>("MarkdownView.BlockSpacing") == 1);
  assert(theme->get<int>("MarkdownView.Heading1.MarginBefore") == 0);
  assert((theme->get<std::optional<Color>>("MarkdownView.Class.owner.ForegroundColor") == Color { 0x4A, 0x1C, 0x18 }));
  assert((theme->get<std::string>("MarkdownView.Class.owner.Alignment") == "RIGHT"));
  assert((theme->get<std::optional<Color>>("MarkdownView.Class.owner.BarColor") == Color { 0xE4, 0x56, 0x49 }));
  assert((theme->get<Insets>("MarkdownView.Class.owner.Padding") == Insets { 0, 1, 0, 1 }));
  assert((theme->get<std::optional<Color>>("MarkdownView.Callout.NOTE.BarColor") == Color { 0x01, 0x84, 0xBC }));
  assert((theme->get<std::optional<Color>>("MarkdownView.Callout.WARNING.TitleForegroundColor") == Color { 0x8A, 0x5A, 0x00 }));
  assert((theme->get<std::optional<Color>>("MenuItem.DisabledForegroundColor") == Color { 0x6B, 0x6B, 0x6B }));
  auto owner_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("MarkdownView.Class.owner.Border"));
  assert(owner_border and owner_border->is_rounded());
  assert(owner_border->get_stroke() == Stroke::LIGHT);
  assert((owner_border->get_line_color() == Color { 0xE4, 0x56, 0x49 }));
  auto image_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("MarkdownView.Image.Border"));
  assert(image_border and not image_border->is_rounded());
  assert((theme->get<std::optional<Color>>("MarkdownView.Syntax.Keyword.ForegroundColor") == Color { 0x40, 0x78, 0xF2 }));
  assert((theme->get<std::optional<Color>>("MarkdownView.Syntax.Comment.ForegroundColor") == Color { 0x8A, 0x8A, 0x8A }));
  assert((theme->get<std::optional<Color>>("TextArea.Syntax.String.ForegroundColor") == Color { 0xA6, 0x26, 0xA4 }));
  assert(theme->get<Font>("MarkdownView.Syntax.Comment.Font").get_style() == Font::ITALIC);
  assert(theme->get<Font>("MarkdownView.Syntax.Keyword.Font").get_style() == Font::BOLD);
}

void test_example_sixel_theme_file() {
  // The sixel themes sit next to the text ones; the test only checks them
  // when the source tree is found.
  for (auto &&name : { "light", "dark" }) {
    auto path = find_theme_file(name, "sixel");
    if (path.empty()) {
      continue;
    }

    // The pixel metrics the sixel theme derives are applied by its look-and-
    // feel, so initialize it the way the terminal does before loading the
    // file over it.
    auto laf = laf::SixelLookAndFeel { };
    assert(laf.load_theme(path));
    auto theme = laf.get_theme();
    assert(theme->get<Font>("Font").get_size() == 16);
    auto placeholder = theme->get<std::optional<Color>>("TextField.PlaceholderColor");
    assert(placeholder);
    if (std::string_view(name) == "light") {
      assert((*placeholder == Color { 0x6B, 0x6B, 0x6B }));
    } else {
      assert((*placeholder == Color { 0xA3, 0xA3, 0xA3 }));
    }
    // The pixel metrics replace the text theme's cell counts: the menu margin
    // and the button's box padding and icon gap are pixels, not cells.
    assert((theme->get<Insets>("MenuItem.Margin") == Insets { 2, 16, 2, 16 }));
    assert((theme->get<Insets>("Button.Margin") == Insets { 4, 16, 4, 16 }));
    assert((theme->get<Insets>("ToggleButton.Margin") == Insets { 4, 16, 4, 16 }));
    assert(theme->get<unsigned>("Button.IconTextGap") == 8U);
    assert(theme->get<unsigned>("ToggleButton.IconTextGap") == 8U);
    assert(theme->get<std::optional<Color>>("MenuItem.AcceleratorForegroundColor"));
    assert(theme->get<int>("TextAntialiasing") == 16);
    assert(not theme->get<std::optional<Shadow>>("Button.Shadow"));
    assert((theme->get<std::string>("Dialog.ButtonGap") == "WIDE"));
    assert(theme->get<std::optional<Color>>("Window.FlashColor"));
    assert(theme->get<std::optional<Color>>("Dialog.FlashColor"));
    assert(theme->get<std::optional<Color>>("Dialog.FlashColor") != theme->get<std::optional<Color>>("Window.FlashColor"));
    assert(theme->get<double>("Window.FlashOpacity") == 0.35);
    assert(theme->get<int>("Window.FlashPeriod") == 100);
    assert(theme->get<int>("Window.FlashPulses") == 2);
    assert(theme->get<std::optional<Color>>("Slider.TrackColor"));
    assert(theme->get<std::optional<Color>>("Slider.ThumbColor"));
    assert(theme->get<std::optional<Color>>("LevelBar.TrackColor"));
    assert(theme->get<std::optional<Color>>("LevelBar.LevelColor"));
    assert(theme->get<std::optional<Color>>("ProgressBar.TrackColor"));
    assert(theme->get<std::optional<Color>>("ProgressBar.FillColor"));
    assert(theme->get<std::optional<Color>>("ProgressBar.TextColor"));
    assert(theme->get<std::optional<Color>>("ProgressBar.FilledTextColor"));
    assert(theme->get<std::optional<Color>>("TabbedPane.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("TabbedPane.ForegroundColor"));
    assert(theme->get<std::optional<Color>>("TabbedPane.Tab.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("TabbedPane.Tab.ForegroundColor"));
    assert(theme->get<std::optional<Color>>("TabbedPane.Tab.SelectedBackgroundColor"));
    assert(theme->get<std::optional<Color>>("TabbedPane.Tab.SelectedForegroundColor"));
    assert(theme->get<std::optional<Color>>("TabbedPane.Tab.DisabledForegroundColor"));
    assert((theme->get<std::string>("TabbedPane.Tab.Alignment") == "CENTER"));
    assert((theme->get<Insets>("TabbedPane.Tab.Margin") == Insets { 4, 16, 4, 16 }));
    assert(theme->get_border("EmbedView.Border"));
    assert(theme->get<std::optional<Color>>("EmbedView.Caption.ForegroundColor"));
    assert(theme->get<std::optional<Color>>("EmbedView.Caption.BackgroundColor"));
    assert((theme->get<std::string>("EmbedView.MaximizeGlyph") == "[↑]"));
    assert((theme->get<std::string>("EmbedView.RestoreGlyph") == "[↓]"));
    assert(theme->get<std::optional<Color>>("SignalWave.ActiveColor"));
    assert(theme->get<std::optional<Color>>("SignalWave.MutedColor"));
    assert(theme->get<std::optional<Color>>("SignalWave.IdleColor"));
    assert(theme->get<std::optional<Color>>("SignalWave.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("GraphView.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("GraphView.EllipsisColor"));
    assert(theme->get<std::optional<Color>>("GraphView.Node.BorderColor"));
    assert(theme->get<std::optional<Color>>("GraphView.Cluster.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("GraphView.Cluster.BorderColor"));
    assert(theme->get<std::optional<Color>>("GraphView.Cluster.ForegroundColor"));
    assert(theme->get<std::optional<Color>>("GraphView.Edge.Color"));
    assert(theme->get<std::optional<Color>>("GraphView.Hover.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("GraphView.SelectionBackgroundColor"));
    assert(theme->get<std::optional<Color>>("GraphView.SelectionForegroundColor"));
    assert((theme->get<std::string>("GraphView.Highlight.Node.BorderStroke") == "DOUBLE"));
    assert((theme->get<std::string>("GraphView.Highlight.Edge.Stroke") == "HEAVY"));
    assert(theme->get<std::optional<Color>>("GraphView.Highlight.Node.BorderColor"));
    assert(theme->get<std::optional<Color>>("GraphView.Highlight.Edge.Color"));
    assert(theme->get<std::optional<Color>>("GraphView.Highlight.DimColor"));
    assert(not theme->get<bool>("GraphView.Highlight.DimUnhighlighted"));
    assert(theme->get<std::optional<Color>>("GraphView.PaletteColor1"));
    assert(theme->get<std::optional<Color>>("DiagramView.Box.BorderColor"));
    assert(theme->get<std::optional<Color>>("DiagramView.Line.Color"));
    assert(theme->get<std::optional<Color>>("DiagramView.Grid.Color"));
    assert(theme->get<std::optional<Color>>("DiagramView.Axis.Color"));
    assert(theme->get<std::optional<Color>>("DiagramView.Pie.BorderColor"));
    assert(theme->get<std::optional<Color>>("DiagramView.Note.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("DiagramView.Activation.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("DiagramView.Bar.Color"));
    assert(theme->get<std::optional<Color>>("DiagramView.PaletteColor1"));
    assert(theme->get<std::optional<Color>>("Viewport.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("Table.AlternateRowBackgroundColor"));
    auto split_pane_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("SplitPane.Pane.Border"));
    assert(split_pane_border and not split_pane_border->get_background_color());
    assert((theme->get<std::string>("SplitPane.Pane.TitleAlignment") == "LEFT"));
    assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedColor"));
    assert(theme->get<std::optional<Color>>("SplitPane.Pane.TitleForegroundColor"));
    assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedTitleForegroundColor"));
    assert(theme->get<std::optional<Color>>("SplitPane.Pane.TitleBackgroundColor"));
    assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedTitleBackgroundColor"));
    assert(theme->get<std::optional<Color>>("ColorChooser.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("ColorChooser.ForegroundColor"));
    assert(not theme->get_border("ColorChooser.Border"));
    assert(theme->get<int>("MarkdownView.Heading1.Font.Size") == 32);
    assert(theme->get<Font>("MarkdownView.Heading1.Font").get_size() == 32);
    auto quote_bar = std::dynamic_pointer_cast<LineBorder>(theme->get_border("MarkdownView.QuoteBar"));
    assert(quote_bar and quote_bar->get_stroke() == Stroke::LIGHT);
    assert(theme->get<std::optional<Color>>("MarkdownView.Class.owner.ForegroundColor"));
    assert((theme->get<std::string>("MarkdownView.Class.owner.Alignment") == "RIGHT"));
    assert(theme->get<std::optional<Color>>("MarkdownView.Callout.TIP.BarColor"));
    assert((theme->get<Insets>("MarkdownView.QuotePadding") == Insets { 0, 1, 0, 1 }));
    assert(theme->get<std::optional<Shadow>>("ComboBox.Popup.Shadow"));
    assert(not theme->get_border("ToolTip.Border"));
    assert((theme->get<Insets>("ToolTip.Margin") == Insets { 2, 4, 2, 4 }));
    assert(theme->get<std::optional<Color>>("Frame.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("StatusBar.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("StatusBar.InfoForegroundColor"));
    assert(theme->get<std::optional<Color>>("StatusBar.WarnForegroundColor"));
    assert(theme->get<std::optional<Color>>("StatusBar.ErrorForegroundColor"));
    assert(not theme->get_border("Frame.Border"));
    assert(not theme->get_border("MenuBar.Border"));
    assert(not theme->get_border("MenuItem.Border"));
    assert((theme->get<Insets>("PopupMenuSeparator.Margin") == Insets { 2, 2, 2, 2 }));
    assert(not theme->get<std::optional<Shadow>>("ToolTip.Shadow"));
    assert(theme->get<std::optional<Color>>("MarkdownView.Heading1.ForegroundColor"));
    assert(theme->get<std::optional<Color>>("SplitPane.BackgroundColor"));
    assert(theme->get<std::optional<Color>>("SplitPane.ForegroundColor"));
    assert(theme->get_border("SplitPane.Divider"));
    // `none` clears a color the text theme set.
    assert(not theme->get<std::optional<Color>>("Button.FocusBackgroundColor").has_value());
    // The Material corners: the fill radius and the outlined field border.
    assert(theme->get<int>("Button.CornerRadius") == 8);
    assert(theme->get<std::string>("RootPane.Grip.Glyph").empty());
    auto field_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("TextField.Border"));
    assert(field_border and field_border->is_rounded());
  }
}

void test_theme_palette_matches_across_backends() {
  // The text file describes the palette and the sixel file keeps it while
  // overriding pixel metrics, so a role the two backends draw must resolve to
  // the same color. The system keys are compared too: a renamed declaration
  // must not leave the built-in borders on the old palette.
  constexpr std::string_view keys[] = {
      "window",
      "textHighlight",
      "control",
      "Frame.BackgroundColor",
      "Frame.ForegroundColor",
      "RootPane.Title.BackgroundColor",
      "RootPane.Title.ForegroundColor",
      "MenuBar.BackgroundColor",
      "StatusBar.BackgroundColor",
      "StatusBar.InfoForegroundColor",
      "MenuItem.SelectionBackgroundColor",
      "MenuItem.SelectionForegroundColor",
      "PopupMenu.BackgroundColor",
      "ToolTip.BackgroundColor",
      "List.SelectionBackgroundColor",
      "Button.BackgroundColor",
      "TextField.BackgroundColor",
      "TextField.PlaceholderColor",
      "TextArea.BackgroundColor",
      "TextArea.SelectionBackgroundColor",
      "TextArea.MatchBackgroundColor",
      "TextArea.Syntax.Keyword.ForegroundColor",
      "TextArea.Syntax.Type.ForegroundColor",
      "Tree.SelectionBackgroundColor",
      "Table.HeaderBackgroundColor",
      "Table.HeaderForegroundColor",
      "MarkdownView.BackgroundColor",
      "MarkdownView.LinkForegroundColor",
      "MarkdownView.Heading1.ForegroundColor",
      "MarkdownView.QuoteBackgroundColor",
      "MarkdownView.Callout.NOTE.BarColor",
      "MarkdownView.Class.owner.BarColor",
      "MarkdownView.Class.assistant.BarColor",
      "SplitPane.BackgroundColor",
      "SplitPane.Pane.FocusedColor",
      "SplitPane.Pane.TitleForegroundColor",
      "SplitPane.Pane.FocusedTitleForegroundColor",
      "SplitPane.Pane.TitleBackgroundColor",
      "SplitPane.Pane.FocusedTitleBackgroundColor",
      "ColorChooser.BackgroundColor",
      "Dialog.BackgroundColor",
      "Dialog.FlashColor",
      "Window.FlashColor",
      "Switch.TrackSelectedColor",
      "Slider.ThumbColor",
      "LevelBar.LevelColor",
      "ProgressBar.TrackColor",
      "ProgressBar.FillColor",
      "ProgressBar.TextColor",
      "ProgressBar.FilledTextColor",
      "TabbedPane.BackgroundColor",
      "TabbedPane.ForegroundColor",
      "TabbedPane.Tab.BackgroundColor",
      "TabbedPane.Tab.ForegroundColor",
      "TabbedPane.Tab.SelectedBackgroundColor",
      "TabbedPane.Tab.SelectedForegroundColor",
      "TabbedPane.Tab.DisabledForegroundColor",
      "SignalWave.ActiveColor",
      "SignalWave.MutedColor",
      "SignalWave.IdleColor",
      "SignalWave.BackgroundColor",
      "GraphView.BackgroundColor",
      "GraphView.ForegroundColor",
      "GraphView.EllipsisColor",
      "GraphView.Node.BorderColor",
      "GraphView.Node.BackgroundColor",
      "GraphView.Node.ForegroundColor",
      "GraphView.Cluster.BackgroundColor",
      "GraphView.Cluster.BorderColor",
      "GraphView.Cluster.ForegroundColor",
      "GraphView.Edge.Color",
      "GraphView.Edge.OverlapColor",
      "GraphView.Edge.LabelBackgroundColor",
      "GraphView.Hover.BackgroundColor",
      "GraphView.Hover.BorderColor",
      "GraphView.SelectionBackgroundColor",
      "GraphView.SelectionForegroundColor",
      "GraphView.Highlight.Node.BorderColor",
      "GraphView.Highlight.Node.BackgroundColor",
      "GraphView.Highlight.Node.ForegroundColor",
      "GraphView.Highlight.Edge.Color",
      "GraphView.Highlight.Edge.LabelBackgroundColor",
      "GraphView.Highlight.Edge.LabelForegroundColor",
      "GraphView.Highlight.DimColor",
      "GraphView.PaletteColor1",
      "GraphView.PaletteColor2",
      "GraphView.PaletteColor3",
      "GraphView.PaletteColor4",
      "GraphView.PaletteColor5",
      "GraphView.PaletteColor6",
      "GraphView.PaletteColor7",
      "GraphView.PaletteColor8",
      "DiagramView.Box.BorderColor",
      "DiagramView.Line.Color",
      "DiagramView.Grid.Color",
      "DiagramView.Axis.Color",
      "DiagramView.Pie.BorderColor",
      "DiagramView.Frame.BorderColor",
      "DiagramView.Frame.TitleBackgroundColor",
      "DiagramView.Lifeline.Color",
      "DiagramView.Note.BorderColor",
      "DiagramView.Note.BackgroundColor",
      "DiagramView.Activation.BackgroundColor",
      "DiagramView.Bar.Color",
      "DiagramView.Bar.SecondaryColor",
      "DiagramView.PaletteColor1",
      "DiagramView.PaletteColor2",
      "DiagramView.PaletteColor3",
      "DiagramView.PaletteColor4",
      "DiagramView.PaletteColor5",
      "DiagramView.PaletteColor6",
      "DiagramView.PaletteColor7",
      "DiagramView.PaletteColor8",
      "ScrollBar.BackgroundColor",
      "Viewport.BackgroundColor",
  };
  for (auto &&name : { "light", "dark" }) {
    auto text_path = find_theme_file(name);
    auto sixel_path = find_theme_file(name, "sixel");
    if (text_path.empty() or sixel_path.empty()) {
      continue;
    }
    auto text = std::make_shared<TextTheme>();
    auto sixel = std::make_shared<SixelTheme>();
    assert(text->load_file(text_path));
    assert(sixel->load_file(sixel_path));
    for (auto &&key : keys) {
      assert(text->get<std::optional<Color>>(key) == sixel->get<std::optional<Color>>(key));
    }
  }
}

void test_theme_text_install() {
  auto laf = screen.get_look_and_feel();
  assert(laf->load_theme({ }));
  // The generic popup window shades like the other floating windows; the
  // color chooser's popup relies on it.
  assert(laf::LookAndFeel::get<std::optional<Shadow>>("PopupWindow.Shadow"));
  // A field without a hint theme still paints a hint in a muted color.
  assert(laf::LookAndFeel::get<std::optional<Color>>("TextField.PlaceholderColor").has_value());
  // The attention flash keys have built-in defaults.
  assert(laf::LookAndFeel::get<std::optional<Color>>("Window.FlashColor").has_value());
  assert(laf::LookAndFeel::get<double>("Window.FlashOpacity") == 0.35);
  assert(laf::LookAndFeel::get<int>("Window.FlashPeriod") == 100);
  assert(laf::LookAndFeel::get<int>("Window.FlashPulses") == 2);

  laf->load_theme_text(R"(
Button {
    BackgroundColor: #112233
}
)");
  assert((laf::LookAndFeel::get<std::optional<Color>>("Button.BackgroundColor") == Color { 0x11, 0x22, 0x33 }));

  // A second text install starts from the built-in defaults, not from the
  // previous text's values.
  laf->load_theme_text(R"(
Frame {
    BackgroundColor: #445566
}
)");
  assert((laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor") == Color { 0x44, 0x55, 0x66 }));
  assert((laf::LookAndFeel::get<std::optional<Color>>("Button.BackgroundColor") != Color { 0x11, 0x22, 0x33 }));
  assert(laf->load_theme({ }));
}

void test_theme_switch() {
  // The live switch the demo performs: load_theme installs a fresh theme and
  // update_ui reinstalls the values a component took from the old one.
  auto dark = find_theme_file("dark");
  assert(not dark.empty());
  auto light = find_theme_file("light");
  assert(not light.empty());

  auto laf = screen.get_look_and_feel();
  assert(laf->load_theme({}));
  // Every built-in color is a theme resource, so the switch replaces the
  // values it installed on the components before.
  assert(is_theme_resource(*laf::LookAndFeel::get<std::optional<Color>>("MenuBar.BackgroundColor")));
  assert(is_theme_resource(*laf::LookAndFeel::get<std::optional<Color>>("Panel.ForegroundColor")));
  assert(is_theme_resource(*laf::LookAndFeel::get<std::optional<Color>>("TextArea.BackgroundColor")));
  auto field = make_component<TextField>();
  auto light_background = field->get_background_color();
  assert(light_background.has_value());

  auto bar = make_component<MenuBar>();
  auto menu = make_component<Menu>("Theme");
  menu->add(make_component<RadioButtonMenuItem>("light"));
  bar->add(menu);
  auto panel = make_component<Panel>();
  auto built_in_bar = bar->get_background_color();
  auto built_in_panel = panel->get_foreground_color();

  assert(laf->load_theme(light));
  std::shared_ptr<Component> component = field;
  component->update_ui();
  laf::update_ui_tree(*bar);
  laf::update_ui_tree(*panel);
  assert(bar->get_background_color() != built_in_bar);
  assert(panel->get_foreground_color() != built_in_panel);
  assert(bar->get_background_color() == laf::LookAndFeel::get<std::optional<Color>>("MenuBar.BackgroundColor"));
  assert(panel->get_foreground_color() == laf::LookAndFeel::get<std::optional<Color>>("Panel.ForegroundColor"));

  assert(laf->load_theme(dark));
  component->update_ui();
  assert((field->get_background_color() == Color { 0x36, 0x36, 0x36 }));

  assert(laf->load_theme({}));
  component->update_ui();
  assert(field->get_background_color() == light_background);
}

void test_theme_switch_on_a_frame() {
  // The same switch on a whole frame, with a menu popup open: the demo stops
  // its event loop from the menu item and then walks the frame and the open
  // popups, so the walk must survive a themed tree and a showing popup.
  auto laf = screen.get_look_and_feel();
  assert(laf->load_theme({ }));

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  assert(frame->get_background_color() == laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor"));
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BoxLayout>(content.get(), BoxLayout::Y));

  auto bold = make_component<ToggleButton>("Bold");
  bold->set_tool_tip_text("Toggle bold text");
  content->add(bold);
  auto italic = make_component<CheckBox>("Italic");
  italic->set_tool_tip_text("Toggle italic text");
  content->add(italic);
  auto guides = make_component<Switch>("Show guides");
  content->add(guides);
  auto city = make_component<ComboBox>(std::vector<std::string> { "Paris", "London", "Rome" });
  city->set_editable(true);
  city->set_tool_tip_text("Type a city or pick one");
  content->add(city);
  auto field = make_component<TextField>("text", 12);
  field->set_tool_tip_text("The comment the dialogs edit.\nEnter commits the field.");
  content->add(field);

  auto bar = make_component<MenuBar>();
  auto theme_menu = make_component<Menu>("Theme");
  auto dark_item = make_component<RadioButtonMenuItem>("dark");
  dark_item->set_selected(true);
  theme_menu->add(dark_item);
  bar->add(theme_menu);
  frame->set_menu_bar(bar);

  auto dialog = make_component<Dialog>(frame);
  auto dialog_content = make_component<Panel>();
  dialog_content->set_layout(std::make_shared<BoxLayout>(dialog_content.get(), BoxLayout::Y));
  dialog_content->add(make_component<TextField>("dialog text", 12));
  dialog->add(dialog_content);

  frame->set_visible(true);
  theme_menu->set_popup_menu_visible(true);

  // A tip showing while the theme is replaced must survive (or come down
  // cleanly) the tree walk and the reattach.
  ToolTipManager::set_initial_delay(std::chrono::milliseconds { 0 });
  bold->dispatch_event<MouseOverEvent>(MouseOverEvent::MOUSE_ENTERED, InputEvent::NO_MODIFIERS, 0, 0);
  screen.run_pending_timers();

  // The click on the row closes the popup before the action stops the loop.
  MenuSelectionManager::single->clear_selected_path();

  // The editable combo's editor owns the focus across the tree walk.
  city->request_focus(FocusEvent::Cause::ACTIVATION);
  assert(city->get_editor() and city->get_editor()->is_focus_owner());

  auto dark = find_theme_file("dark");
  assert(not dark.empty());
  assert(laf->load_theme(dark));
  laf::update_ui_tree(*frame);
  laf::update_ui_tree(*dialog);
  laf::reattach_frame(frame);
  assert(frame->get_background_color() == laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor"));
  assert(city->get_editor() and city->get_editor()->is_focus_owner());

  bold->dispatch_event<MouseOverEvent>(MouseOverEvent::MOUSE_EXITED, InputEvent::NO_MODIFIERS, 0, 0);
  frame->set_visible(false);
  ToolTipManager::set_initial_delay(std::chrono::milliseconds { 750 });
  assert(laf->load_theme({ }));
}

void test_none_border_and_margin() {
  // `none` is the explicit "no object": the theme builds neither a Border nor
  // an Insets for the component, and the built-in defaults stay cleared.
  auto laf = screen.get_look_and_feel();
  laf->load_theme_text(
      "Button {\n"
      "    Border: none\n"
      "    Margin: none\n"
      "}\n");
  assert(not laf::LookAndFeel::get_border("Button.Border"));
  assert(not laf::LookAndFeel::get<std::optional<Insets>>("Button.Margin"));
  auto button = make_component<Button>("Button");
  assert(not button->get_border());
  assert(not button->get_margin());
  assert(laf->load_theme({ }));
}

// A theme made from text changes what LookAndFeel::get sees only while its
// scope is alive; the installed theme survives.
void test_theme_scope() {
  auto laf = screen.get_look_and_feel();
  assert(laf->load_theme({ }));
  auto base = laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor");
  auto installed = laf->get_theme();

  auto preview = laf->make_theme_text("Frame {\n    BackgroundColor: #123456\n}\n");
  assert(preview);
  assert(laf->get_theme() == installed);
  assert(laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor") == base);
  {
    laf::LookAndFeel::ThemeScope scope(preview);
    assert((laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor") == Color { 0x12, 0x34, 0x56 }));
  }
  assert(laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor") == base);
  assert(laf->get_theme() == installed);
}

// The sixel theme owns the raster font and the metrics a font edit produces;
// the screen resolves them through the active theme.
void test_sixel_theme_metrics() {
  auto laf = laf::SixelLookAndFeel { Dimension { 16, 32 } };
  auto theme = std::dynamic_pointer_cast<SixelTheme>(laf.make_theme_text("Font {\n    Size: 24\n}\n"));
  assert(theme);
  auto metrics = theme->get_text_metrics();
  assert(metrics);
  assert(metrics->get_line_height() == 48);
  assert(theme->get_glyph_font());

  // The built-in defaults install through load_theme's empty path; they need
  // the same raster font and metrics as a theme made from text.
  assert(laf.load_theme({}));
  auto installed = std::dynamic_pointer_cast<SixelTheme>(laf.get_theme());
  assert(installed and installed->get_text_metrics() and installed->get_glyph_font());

  // The sixel built-in defaults are the Zed-like neutral scheme.
  auto button_face = installed->get<std::optional<Color>>("Button.BackgroundColor");
  assert(button_face and *button_face == (Color { 0x61, 0xAF, 0xEF }));
  // The color must point back at the theme, or a component keeps it across a
  // theme switch (install_colors only replaces theme resources).
  assert(is_theme_resource(*button_face));
  assert((installed->get<std::optional<Color>>("Frame.BackgroundColor") == Color { 0x1E, 0x1E, 0x1E }));
  assert(installed->get<int>("Dialog.CornerRadius") == 8);
  assert(installed->get<std::string>("RootPane.Grip.Glyph").empty());
  assert(not installed->get_border("Frame.Border"));
}

// A Dialog block in the theme overrides the Window.Flash* keys for dialogs
// alone; a key the Dialog block leaves out falls back to the Window one.
void test_dialog_flash_scope() {
  auto laf = screen.get_look_and_feel();
  assert(laf->load_theme({}));
  laf->load_theme_text(R"(
Window {
    FlashColor: #112233
    FlashOpacity: 0.25
    FlashPeriod: 40
    FlashPulses: 3
}
Dialog {
    FlashColor: #445566
    FlashPeriod: 60
}
)");

  auto frame = make_component<Frame>();
  auto dialog = make_component<Dialog>(frame, "Dialog", Dialog::ModalityType::MODELESS);
  assert((laf::LookAndFeel::get<std::optional<Color>>(frame.get(), "Window.FlashColor") == Color { 0x11, 0x22, 0x33 }));
  assert((laf::LookAndFeel::get<std::optional<Color>>(dialog.get(), "Window.FlashColor") == Color { 0x44, 0x55, 0x66 }));
  assert(laf::LookAndFeel::get<double>(dialog.get(), "Window.FlashOpacity", 0.0) == 0.25);
  assert(laf::LookAndFeel::get<int>(dialog.get(), "Window.FlashPeriod", 0) == 60);
  assert(laf::LookAndFeel::get<int>(dialog.get(), "Window.FlashPulses", 0) == 3);
  // The dialog's own keys still resolve under the scope.
  assert(dialog->get_background_color().has_value());
  assert(laf->load_theme({}));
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
  test_border_types();
  test_none_border_and_margin();
  test_stroke_none();
  test_root_pane_chrome_defaults();
  test_example_theme_file();
  test_example_sixel_theme_file();
  test_theme_palette_matches_across_backends();
  test_theme_text_install();
  test_theme_switch();
  test_theme_switch_on_a_frame();
  test_theme_scope();
  test_dialog_flash_scope();
  test_sixel_theme_metrics();
  std::fprintf(stderr, "test_Theme: ok\n");
}
