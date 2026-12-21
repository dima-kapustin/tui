#include <tui++/terminal/sixel/SixelTheme.h>

#include <tui++/Border.h>
#include <tui++/Color.h>
#include <tui++/Font.h>
#include <tui++/Insets.h>
#include <tui++/Point.h>
#include <tui++/Shadow.h>
#include <tui++/Stroke.h>
#include <tui++/border/LineBorder.h>

#include <algorithm>
#include <optional>
#include <string>

namespace tui {

namespace {

// A Zed-like dark palette with neutral greys for the canvas, panels, borders
// and selections, and the One Dark syntax colours.
constexpr Color Blue { 0x61, 0xAF, 0xEF };
constexpr Color Cyan { 0x56, 0xB6, 0xC2 };
constexpr Color Purple { 0xC6, 0x78, 0xDD };
constexpr Color Red { 0xE0, 0x6C, 0x75 };
constexpr Color Yellow { 0xE5, 0xC0, 0x7B };
constexpr Color Green { 0x98, 0xC3, 0x79 };
constexpr Color Orange { 0xD1, 0x9A, 0x66 };
constexpr Color Primary { 0x61, 0xAF, 0xEF };
constexpr Color OnPrimary { 0x16, 0x16, 0x16 };
constexpr Color PrimaryContainer { 0x38, 0x38, 0x38 };
constexpr Color OnPrimaryContainer { 0xE0, 0xE0, 0xE0 };
constexpr Color Secondary { 0x56, 0xB6, 0xC2 };
constexpr Color SecondaryContainer { 0x3D, 0x3D, 0x3D };
constexpr Color OnSecondaryContainer { 0xD4, 0xD4, 0xD4 };
constexpr Color Tertiary { 0xC6, 0x78, 0xDD };
constexpr Color Error { 0xE0, 0x6C, 0x75 };
constexpr Color ErrorContainer { 0x4A, 0x2A, 0x2F };
constexpr Color OnErrorContainer { 0xF2, 0xC1, 0xC6 };
constexpr Color Surface { 0x1E, 0x1E, 0x1E };
constexpr Color OnSurface { 0xD4, 0xD4, 0xD4 };
constexpr Color SurfaceBright { 0x4A, 0x4A, 0x4A };
constexpr Color SurfaceContainerLowest { 0x14, 0x14, 0x14 };
constexpr Color SurfaceContainerLow { 0x18, 0x18, 0x18 };
constexpr Color SurfaceContainer { 0x25, 0x25, 0x25 };
constexpr Color SurfaceContainerHigh { 0x2D, 0x2D, 0x2D };
constexpr Color SurfaceContainerHighest { 0x36, 0x36, 0x36 };
constexpr Color OnSurfaceVariant { 0xA3, 0xA3, 0xA3 };
constexpr Color Outline { 0x6B, 0x6B, 0x6B };
constexpr Color OutlineVariant { 0x40, 0x40, 0x40 };
constexpr Color InverseSurface { 0x2D, 0x2D, 0x2D };
constexpr Color InverseOnSurface { 0xD4, 0xD4, 0xD4 };
constexpr Color Warning { 0xE5, 0xC0, 0x7B };
constexpr Color WarningContainer { 0x4A, 0x3F, 0x2A };
constexpr Color Positive { 0x98, 0xC3, 0x79 };
constexpr Color Info { 0x56, 0xB6, 0xC2 };

struct TokenDefault {
  char const *kind;
  Color color;
};

constexpr TokenDefault token_defaults[] = {
    { "Keyword", Purple },
    { "Type", Yellow },
    { "Namespace", Red },
    { "Function", Blue },
    { "MemberFunction", Blue },
    { "MemberData", OnSurface },
    { "Constant", Orange },
    { "String", Green },
    { "Number", Orange },
    { "Comment", Outline },
    { "Preprocessor", Cyan },
};

struct CalloutDefault {
  char const *kind;
  Color color;
};

constexpr CalloutDefault callout_defaults[] = {
    { "NOTE", Cyan },
    { "TIP", Green },
    { "IMPORTANT", Purple },
    { "WARNING", Yellow },
    { "CAUTION", Red },
};

constexpr Color palette_colors[] = { Blue, Cyan, Purple, Red, Yellow, Green, Orange, Outline };

}

void SixelTheme::init() {
  TextTheme::init();

  // The default font fills one cell; its size is the cell width in pixels.
  put("Font", Font { "Monospaced", this->cell_size.width, Font::PLAIN });

  // The Markdown heading sizes: two cells down to one, so a level stands out
  // without leaving the document's line grid. The text theme defines each
  // level's style, underline and capitals; these keys replace its (cell-
  // ignored) size with the pixel value.
  constexpr int heading_sizes[][2] = {
      { 2, 1 }, { 7, 4 }, { 3, 2 }, { 5, 4 }, { 9, 8 }, { 1, 1 },
  };
  for (auto level = 1; level <= 6; ++level) {
    auto const &size = heading_sizes[level - 1];
    put("MarkdownView.Heading" + std::to_string(level) + ".Font.Size", std::max(1, this->cell_size.width * size[0] / size[1]));
  }

  // The pixel metrics: the font fills one cell, the insets are pixel values
  // and scale with the cell size.
  auto const cell = std::max(1, this->cell_size.width);
  put("Button.IconTextGap", unsigned(cell / 2));
  put("ToggleButton.IconTextGap", unsigned(cell / 2));
  auto const menu_margin = make_resource<Insets>(2, cell, 2, cell);
  put("MenuItem.Margin", menu_margin);
  put("Menu.Margin", menu_margin);
  auto const field_margin = make_resource<Insets>(cell / 4, cell * 3 / 4, cell / 4, cell * 3 / 4);
  put("ComboBox.Margin", field_margin);
  put("TextField.Margin", field_margin);
  auto const button_margin = make_resource<Insets>(cell / 4, cell, cell / 4, cell);
  put("Button.Margin", button_margin);
  put("ToggleButton.Margin", button_margin);
  put("TabbedPane.Tab.Margin", button_margin);
  put("PopupMenuSeparator.Margin", make_resource<Insets>(2, 2, 2, 2));
  put("ToolTip.Margin", make_resource<Insets>(2, cell / 4, 2, cell / 4));
  put("MarkdownView.QuotePadding", make_resource<Insets>(0, 1, 0, 1));

  // Antialiasing shades per glyph; 0 draws hard-edged text. The stem
  // darkening (0..100 percent) gives the outline face the weight of the
  // terminal's hinted cell font.
  put("TextAntialiasing", 16);
  put("TextStemDarkening", 50);

  // A color put must be a theme resource: the look-and-feel replaces a
  // component's face only while it points back at the theme, so a raw Color
  // would survive a later theme switch.
  auto color = [this](char const *key, Color const &value) {
    put(key, make_resource(value));
  };

  // The color of a pixel no window paints, when the terminal does not report
  // its own background.
  color("Screen.BackgroundColor", Surface);

  // The system colors, in the theme's roles.
  color("window", Surface);
  color("windowText", OnSurface);
  color("windowBorder", Outline);
  color("menu", SurfaceContainer);
  color("menuText", OnSurface);
  color("text", Surface);
  color("textText", OnSurface);
  color("textHighlight", SecondaryContainer);
  color("textHighlightText", OnSecondaryContainer);
  color("textInactiveText", OnSurfaceVariant);
  color("control", SurfaceContainerHigh);
  color("controlText", OnSurface);
  color("controlHighlight", SurfaceBright);
  color("controlLtHighlight", SurfaceContainerLowest);
  color("controlShadow", OutlineVariant);
  color("controlDkShadow", Outline);
  color("scrollbar", SurfaceContainerLow);
  color("info", InverseSurface);
  color("infoText", InverseOnSurface);

  auto border = [this](Stroke stroke, Color color, bool rounded = false) {
    return BorderFactory { [this, stroke, color, rounded] {
      return make_shared_resource<LineBorder>(stroke, color, std::nullopt, rounded);
    } };
  };
  auto clear_border = [this](char const *key) {
    put(key, std::shared_ptr<Border> { });
  };
  auto popup_shadow = make_resource<Shadow>(BLACK_COLOR, 0.3, Point { 0, 4 });

  // The chrome: a flat surface with a Material top app bar, and no bevels or
  // double-line boxes.
  color("Frame.BackgroundColor", Surface);
  color("Frame.ForegroundColor", OnSurface);
  clear_border("Frame.Border");

  put("RootPane.Title.Height", 2);
  put("RootPane.Title.Alignment", std::string("LEFT"));
  put("RootPane.Title.Padding", std::string("NARROW"));
  put("RootPane.Title.Fill", true);
  color("RootPane.Title.BackgroundColor", SurfaceContainer);
  color("RootPane.Title.ForegroundColor", OnSurface);
  put("RootPane.Control.Padding", std::string("NARROW"));
  put("RootPane.Control.Gap", std::string("NONE"));
  put("RootPane.Close.Glyph", std::string("×"));
  color("RootPane.Close.BackgroundColor", SurfaceContainer);
  color("RootPane.Close.ForegroundColor", OnSurfaceVariant);
  put("RootPane.Maximize.Glyph", std::string("↑"));
  put("RootPane.Maximize.RestoreGlyph", std::string("↓"));
  color("RootPane.Maximize.BackgroundColor", SurfaceContainer);
  color("RootPane.Maximize.ForegroundColor", OnSurfaceVariant);
  // The Material surface has no corner grip; the window edges resize.
  put("RootPane.Grip.Glyph", std::string(""));

  color("Panel.ForegroundColor", OnSurface);
  color("MenuBar.BackgroundColor", SurfaceContainer);
  color("MenuBar.ForegroundColor", OnSurface);
  color("StatusBar.BackgroundColor", SurfaceContainer);
  color("StatusBar.ForegroundColor", OnSurface);
  color("StatusBar.InfoForegroundColor", Info);
  color("StatusBar.WarnForegroundColor", Warning);
  color("StatusBar.ErrorForegroundColor", Error);

  color("MenuItem.BackgroundColor", SurfaceContainer);
  color("MenuItem.ForegroundColor", OnSurface);
  color("MenuItem.DisabledForegroundColor", OnSurfaceVariant);
  color("MenuItem.AcceleratorForegroundColor", OnSurfaceVariant);
  color("MenuItem.SelectionBackgroundColor", SecondaryContainer);
  color("MenuItem.SelectionForegroundColor", OnSecondaryContainer);

  // Menus and popups: a raised surface container with rounded corners and a
  // tight shadow instead of a border.
  color("PopupMenu.BackgroundColor", SurfaceContainer);
  color("PopupMenu.ForegroundColor", OnSurface);
  clear_border("PopupMenu.Border");
  put("PopupMenu.CornerRadius", 8);
  put("PopupMenu.Shadow", popup_shadow);
  color("Popup.BackgroundColor", SurfaceContainer);
  color("Popup.ForegroundColor", OnSurface);
  clear_border("Popup.Border");
  put("Popup.CornerRadius", 8);
  put("Popup.Shadow", popup_shadow);
  color("ComboBox.Popup.BackgroundColor", SurfaceContainer);
  color("ComboBox.Popup.ForegroundColor", OnSurface);
  clear_border("ComboBox.Popup.Border");
  put("ComboBox.Popup.CornerRadius", 8);
  put("ComboBox.Popup.Shadow", popup_shadow);
  put("PopupWindow.Shadow", popup_shadow);

  color("ToolTip.BackgroundColor", InverseSurface);
  color("ToolTip.ForegroundColor", InverseOnSurface);
  clear_border("ToolTip.Border");
  put("ToolTip.CornerRadius", 8);
  put("ToolTip.Shadow", std::optional<Shadow> { });

  color("List.BackgroundColor", SurfaceContainer);
  color("List.ForegroundColor", OnSurface);
  color("List.SelectionBackgroundColor", SecondaryContainer);
  color("List.SelectionForegroundColor", OnSecondaryContainer);

  // The button family: flat tonal fills, no bezel, rounded corners; the focus
  // is the keyboard underline, as on the text screen.
  color("Button.BackgroundColor", Primary);
  color("Button.ForegroundColor", OnPrimary);
  color("Button.DisabledForegroundColor", OnSurfaceVariant);
  put("Button.FocusBackgroundColor", std::optional<Color> { });
  put("Button.FocusForegroundColor", std::optional<Color> { });
  put("Button.Shadow", std::optional<Shadow> { });
  clear_border("Button.Border");
  put("Button.CornerRadius", 8);
  color("ToggleButton.BackgroundColor", SecondaryContainer);
  color("ToggleButton.ForegroundColor", OnSecondaryContainer);
  color("ToggleButton.DisabledForegroundColor", OnSurfaceVariant);
  put("ToggleButton.FocusBackgroundColor", std::optional<Color> { });
  put("ToggleButton.FocusForegroundColor", std::optional<Color> { });
  put("ToggleButton.Shadow", std::optional<Shadow> { });
  clear_border("ToggleButton.Border");
  put("ToggleButton.CornerRadius", 8);
  color("CheckBox.BackgroundColor", Surface);
  color("CheckBox.ForegroundColor", OnSurface);
  color("CheckBox.DisabledForegroundColor", OnSurfaceVariant);
  color("RadioButton.BackgroundColor", Surface);
  color("RadioButton.ForegroundColor", OnSurface);
  color("RadioButton.DisabledForegroundColor", OnSurfaceVariant);
  color("DropDownButton.BackgroundColor", SurfaceContainerLow);
  color("DropDownButton.ForegroundColor", OnSurface);
  color("DropDownButton.DisabledForegroundColor", OnSurfaceVariant);

  color("ComboBox.BackgroundColor", SurfaceContainerLow);
  color("ComboBox.ForegroundColor", OnSurface);
  color("ComboBox.DisabledForegroundColor", OnSurfaceVariant);
  put("ComboBox.CornerRadius", 8);
  color("ComboBox.DropDownButton.BackgroundColor", SurfaceContainerLow);
  color("ComboBox.DropDownButton.ForegroundColor", OnSurface);
  color("ComboBox.DropDownButton.DisabledForegroundColor", OnSurfaceVariant);

  color("Switch.BackgroundColor", Surface);
  color("Switch.ForegroundColor", OnSurface);
  color("Switch.DisabledForegroundColor", OnSurfaceVariant);
  color("Switch.TrackColor", OutlineVariant);
  color("Switch.TrackSelectedColor", Primary);
  color("Switch.ThumbColor", SurfaceContainerLowest);

  color("TextField.BackgroundColor", SurfaceContainerLow);
  color("TextField.ForegroundColor", OnSurface);
  color("TextField.SelectionBackgroundColor", PrimaryContainer);
  color("TextField.SelectionForegroundColor", OnPrimaryContainer);
  color("TextField.PlaceholderColor", OnSurfaceVariant);
  put("TextField.CornerRadius", 8);
  put("TextField.Border", border(Stroke::LIGHT, Outline, true));

  color("TextArea.BackgroundColor", Surface);
  color("TextArea.ForegroundColor", OnSurface);
  color("TextArea.SelectionBackgroundColor", PrimaryContainer);
  color("TextArea.SelectionForegroundColor", OnPrimaryContainer);
  color("TextArea.MatchBackgroundColor", WarningContainer);
  color("TextArea.OccurrenceBackgroundColor", SurfaceContainerHigh);
  color("TextArea.MessageForegroundColor", Error);
  color("TextArea.PlaceholderForegroundColor", OnSurfaceVariant);

  auto put_syntax = [this, &color](std::string_view prefix) {
    for (auto const &token : token_defaults) {
      auto key = std::string(prefix) + "Syntax." + token.kind + ".ForegroundColor";
      color(key.c_str(), token.color);
    }
  };
  put_syntax("TextArea.");
  put_syntax("MarkdownView.");

  color("Tree.BackgroundColor", SurfaceContainerLow);
  color("Tree.ForegroundColor", OnSurface);
  color("Tree.SelectionBackgroundColor", SecondaryContainer);
  color("Tree.SelectionForegroundColor", OnSecondaryContainer);
  color("Tree.InactiveSelectionBackgroundColor", SurfaceContainerHigh);
  color("Tree.InactiveSelectionForegroundColor", OnSurface);
  color("Tree.HashColor", OutlineVariant);

  auto put_table = [this, &border, &color](std::string_view prefix) {
    auto key = [&prefix](std::string_view name) {
      return std::string(prefix) + std::string(name);
    };
    auto put_key_color = [&](std::string_view name, Color const &value) {
      auto full = key(name);
      color(full.c_str(), value);
    };
    put_key_color("BackgroundColor", SurfaceContainerLow);
    put_key_color("AlternateRowBackgroundColor", SurfaceContainer);
    put_key_color("ForegroundColor", OnSurface);
    put_key_color("SelectionBackgroundColor", SecondaryContainer);
    put_key_color("SelectionForegroundColor", OnSecondaryContainer);
    put_key_color("HeaderBackgroundColor", SurfaceContainerHigh);
    put_key_color("HeaderForegroundColor", OnSurfaceVariant);
    put_key_color("HeaderFocusBackgroundColor", PrimaryContainer);
    put_key_color("HeaderFocusForegroundColor", OnPrimaryContainer);
    auto grid = border(Stroke::LIGHT, OutlineVariant);
    put(key("Grid.Vertical"), grid);
    put(key("Grid.Horizontal"), grid);
    put(key("ShowVerticalLines"), false);
    put(key("ShowHorizontalLines"), true);
  };
  put_table("Table.");
  put_table("MarkdownView.Table.");

  color("MarkdownView.BackgroundColor", Surface);
  color("MarkdownView.ForegroundColor", OnSurface);
  color("MarkdownView.HeadingForegroundColor", OnSurface);
  color("MarkdownView.LinkForegroundColor", Primary);
  color("MarkdownView.CodeBackgroundColor", SurfaceContainerHigh);
  color("MarkdownView.CodeForegroundColor", OnSurface);
  put("MarkdownView.QuoteBar.Stroke", std::string("LIGHT"));
  color("MarkdownView.QuoteBar.Color", Primary);
  color("MarkdownView.MarkerForegroundColor", OnSurfaceVariant);
  color("MarkdownView.RuleColor", OutlineVariant);
  color("MarkdownView.QuoteForegroundColor", OnSurfaceVariant);
  color("MarkdownView.QuoteBackgroundColor", SurfaceContainer);
  color("MarkdownView.SelectionBackgroundColor", PrimaryContainer);
  color("MarkdownView.SelectionForegroundColor", OnPrimaryContainer);
  for (auto const &callout : callout_defaults) {
    auto prefix = std::string { "MarkdownView.Callout." } + callout.kind + '.';
    auto bar = prefix + "BarColor";
    auto title = prefix + "TitleForegroundColor";
    color(bar.c_str(), callout.color);
    color(title.c_str(), callout.color);
  }
  color("MarkdownView.Class.owner.ForegroundColor", OnErrorContainer);
  color("MarkdownView.Class.owner.BackgroundColor", ErrorContainer);
  color("MarkdownView.Class.owner.BarColor", Error);
  put("MarkdownView.Class.owner.Border", border(Stroke::LIGHT, Error, true));
  color("MarkdownView.Class.assistant.ForegroundColor", OnPrimaryContainer);
  color("MarkdownView.Class.assistant.BackgroundColor", PrimaryContainer);
  color("MarkdownView.Class.assistant.BarColor", Primary);
  put("MarkdownView.Class.assistant.Border", border(Stroke::LIGHT, Primary, true));
  put("MarkdownView.Image.Border", border(Stroke::LIGHT, OutlineVariant));
  color("MarkdownView.Heading1.ForegroundColor", Primary);
  color("MarkdownView.Heading2.ForegroundColor", Tertiary);
  color("MarkdownView.Heading3.ForegroundColor", Secondary);

  put("EmbedView.Border", border(Stroke::LIGHT, OutlineVariant));
  color("EmbedView.Caption.ForegroundColor", OnSurfaceVariant);
  color("EmbedView.Caption.BackgroundColor", SurfaceContainerHigh);

  color("SplitPane.BackgroundColor", Surface);
  color("SplitPane.ForegroundColor", OnSurfaceVariant);
  put("SplitPane.Divider", border(Stroke::LIGHT, OutlineVariant));
  put("SplitPane.Pane.Border", border(Stroke::LIGHT, OutlineVariant));
  color("SplitPane.Pane.FocusedColor", Primary);
  color("SplitPane.Pane.TitleForegroundColor", OnSurfaceVariant);
  color("SplitPane.Pane.FocusedTitleForegroundColor", OnSurface);
  color("SplitPane.Pane.TitleBackgroundColor", Surface);
  color("SplitPane.Pane.FocusedTitleBackgroundColor", Surface);

  color("TabbedPane.BackgroundColor", Surface);
  color("TabbedPane.ForegroundColor", OnSurface);
  color("TabbedPane.Tab.BackgroundColor", SurfaceContainer);
  color("TabbedPane.Tab.ForegroundColor", OnSurfaceVariant);
  color("TabbedPane.Tab.SelectedBackgroundColor", SecondaryContainer);
  color("TabbedPane.Tab.SelectedForegroundColor", OnSecondaryContainer);
  color("TabbedPane.Tab.DisabledForegroundColor", Outline);

  color("ColorChooser.BackgroundColor", SurfaceContainerHigh);
  color("ColorChooser.ForegroundColor", OnSurface);
  clear_border("ColorChooser.Border");
  put("ColorChooser.CornerRadius", 8);

  color("Window.FlashColor", Primary);

  put("Dialog.ButtonGap", std::string("WIDE"));
  color("Dialog.BackgroundColor", SurfaceContainerHigh);
  color("Dialog.ForegroundColor", OnSurface);
  clear_border("Dialog.Border");
  put("Dialog.CornerRadius", 8);
  put("Dialog.Shadow", popup_shadow);

  color("Slider.TrackColor", OutlineVariant);
  color("Slider.ThumbColor", Primary);
  color("LevelBar.TrackColor", SurfaceContainerHighest);
  color("LevelBar.LevelColor", Primary);
  color("ProgressBar.TrackColor", SurfaceContainerHighest);
  color("ProgressBar.FillColor", Primary);
  color("ProgressBar.TextColor", OnSurface);
  color("ProgressBar.FilledTextColor", OnPrimary);

  color("SignalWave.BackgroundColor", SurfaceContainer);
  color("SignalWave.ForegroundColor", OnSurface);
  color("SignalWave.ActiveColor", Primary);
  color("SignalWave.MutedColor", Warning);
  color("SignalWave.IdleColor", Outline);
  put("SignalWave.Height", 3);

  color("GraphView.BackgroundColor", Surface);
  color("GraphView.ForegroundColor", OnSurface);
  color("GraphView.EllipsisColor", Warning);
  color("GraphView.Node.BorderColor", Outline);
  color("GraphView.Node.BackgroundColor", SurfaceContainerLow);
  color("GraphView.Node.ForegroundColor", OnSurface);
  color("GraphView.Cluster.BackgroundColor", SurfaceContainer);
  color("GraphView.Cluster.BorderColor", OutlineVariant);
  color("GraphView.Cluster.ForegroundColor", OnSurface);
  color("GraphView.Edge.Color", Outline);
  color("GraphView.Edge.OverlapColor", OutlineVariant);
  color("GraphView.Edge.LabelBackgroundColor", Surface);
  color("GraphView.Hover.BackgroundColor", SurfaceContainerHigh);
  color("GraphView.Hover.BorderColor", Primary);
  color("GraphView.SelectionBackgroundColor", SecondaryContainer);
  color("GraphView.SelectionForegroundColor", OnSecondaryContainer);
  color("GraphView.Highlight.Node.BorderColor", Primary);
  color("GraphView.Highlight.Node.BackgroundColor", SurfaceContainerLow);
  color("GraphView.Highlight.Node.ForegroundColor", OnSurface);
  color("GraphView.Highlight.Edge.Color", Primary);
  color("GraphView.Highlight.Edge.LabelBackgroundColor", Surface);
  color("GraphView.Highlight.Edge.LabelForegroundColor", Primary);
  color("GraphView.Highlight.DimColor", Outline);
  color("ScrollBar.BackgroundColor", SurfaceContainer);
  color("ScrollBar.ForegroundColor", OnSurfaceVariant);
  color("Viewport.BackgroundColor", Surface);

  color("DiagramView.Box.BorderColor", Primary);
  color("DiagramView.Line.Color", Outline);
  color("DiagramView.Grid.Color", OutlineVariant);
  color("DiagramView.Axis.Color", Outline);
  color("DiagramView.Pie.BorderColor", Outline);
  color("DiagramView.Frame.BorderColor", OutlineVariant);
  color("DiagramView.Frame.TitleBackgroundColor", SurfaceContainerHigh);
  color("DiagramView.Activation.BorderColor", Outline);
  color("DiagramView.Activation.BackgroundColor", SurfaceContainer);
  color("DiagramView.Lifeline.Color", OutlineVariant);
  color("DiagramView.Note.BorderColor", OutlineVariant);
  color("DiagramView.Note.BackgroundColor", SurfaceContainerHigh);
  color("DiagramView.Bar.Color", Primary);
  color("DiagramView.Bar.SecondaryColor", OutlineVariant);

  for (auto i = 0; i < int(std::size(palette_colors)); ++i) {
    auto name = std::to_string(i + 1);
    auto graph = "GraphView.PaletteColor" + name;
    auto diagram = "DiagramView.PaletteColor" + name;
    color(graph.c_str(), palette_colors[i]);
    color(diagram.c_str(), palette_colors[i]);
  }
}

void SixelTheme::finalize() {
  auto levels = get<int>("TextAntialiasing", 16);
  auto stem_darkening = get<int>("TextStemDarkening", 0);
  this->glyph_font = this->glyph_font_provider
      ? this->glyph_font_provider(levels, stem_darkening)
      : std::make_shared<SixelFont>(levels, stem_darkening);
  this->text_metrics = std::make_shared<SixelTextMetrics>(get<Font>("Font", Font { }), this->glyph_font);
}

}
