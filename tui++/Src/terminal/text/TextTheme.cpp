#include <tui++/terminal/text/TextTheme.h>

#include <tui++/border/LineBorder.h>
#include <tui++/border/BevelBorder.h>
#include <tui++/border/EmptyBorder.h>
#include <tui++/border/EtchedBorder.h>

#include <tui++/lookandfeel/SystemColorKeys.h>
#include <tui++/lookandfeel/basic/MarginBorder.h>
#include <tui++/lookandfeel/basic/ButtonBorder.h>

#include <tui++/TextArea.h>

#include <tui++/Insets.h>
#include <tui++/Shadow.h>
#include <tui++/Symbols.h>

#include <tui++/Font.h>

namespace tui {

void TextTheme::init() {
  put( //
      { { "Menu.SubmenuPopupOffsetX", 0 }, //
        { "Menu.SubmenuPopupOffsetY", 0 }, //
        { "Menu.MenuPopupOffsetX", 0 }, //
        { "Menu.MenuPopupOffsetY", 0 }, //
      });

  // The default font used by the graphic (sixel) screen: the size is the
  // glyph width in pixels, the style selects bold/italic. The text screen
  // measures in cells and ignores it.
  put("Font", Font { });

  // Menu label margins, in cells: "MenuItem.Margin" and "Menu.Margin". The
  // graphic theme overrides them in pixels. The separator's side insets align
  // its rule with the item text column.
  put("MenuItem.Margin", make_resource<Insets>(0, 1, 0, 1));
  put("Menu.Margin", make_resource<Insets>(0, 1, 0, 1));
  put("PopupMenuSeparator.Margin", make_resource<Insets>(0, 1, 0, 1));

  init_system_color_defaults();
  init_component_defaults();
  // Tag the built-in colors so a theme switch replaces them like a
  // file-loaded color.
  adopt_colors();
}

void TextTheme::init_system_color_defaults() {
  update_system_colors();

  using namespace SystemColorKeys;
  for (auto &&key : SYSTEM_COLOR_KEYS) {
    put(key, make_resource(get_system_color(key)));
  }
}

void TextTheme::init_component_defaults() {
  // The text area's caret: its form and its blink period in milliseconds
  // (0 keeps it steady). They are theme defaults that set_caret_form /
  // set_caret_blink_rate override.
  put("TextArea.CaretForm", TextArea::CaretForm::BLOCK);
  put("TextArea.CaretBlinkRate", 530);

  auto red = make_resource(RED_COLOR);
  auto black = make_resource(BLACK_COLOR);
  auto white = make_resource(WHITE_COLOR);
  auto yellow = make_resource(YELLOW_COLOR);
  auto gray = make_resource(GRAY_COLOR);
  auto lightGray = make_resource(LIGHT_GRAY_COLOR);
  auto darkGray = make_resource(DARK_GRAY_COLOR);
  auto scrollBarTrack = make_resource<Color>(224, 224, 224);

  auto control = get_color(SystemColorKeys::CONTROL);
  auto controlDkShadow = get_color(SystemColorKeys::CONTROL_DK_SHADOW);
  auto controlHighlight = get_color(SystemColorKeys::CONTROL_HIGHLIGHT);
  auto controlLtHighlight = get_color(SystemColorKeys::CONTROL_LT_HIGHLIGHT);
  auto controlShadow = get_color(SystemColorKeys::CONTROL_SHADOW);
  auto controlText = get_color(SystemColorKeys::CONTROL_TEXT);
  auto menu = get_color(SystemColorKeys::MENU);
  auto menuText = get_color(SystemColorKeys::MENU_TEXT);
  auto textHighlight = get_color(SystemColorKeys::TEXT_HIGHLIGHT);
  auto textHighlightText = get_color(SystemColorKeys::TEXT_HIGHLIGHT_TEXT);
  auto textInactiveText = get_color(SystemColorKeys::TEXT_INACTIVE_TEXT);
  auto windowBorder = get_color(SystemColorKeys::WINDOW_BORDER);
  auto textText = get_color(SystemColorKeys::TEXT_TEXT);
  auto window = get_color(SystemColorKeys::WINDOW);
  auto info = get_color(SystemColorKeys::INFO);
  auto infoText = get_color(SystemColorKeys::INFO_TEXT);

  // The menu system shares the window chrome's accent: the menu bar, the
  // top-level menus (which are menu items) and the popup menus paint on one
  // face, and a selected row takes the border's line color. The shortcut
  // column has its own color ("MenuItem.AcceleratorForegroundColor") so the
  // accelerators read apart from the labels. Every key is a theme property, so
  // a program or a theme file overrides any of them.
  put("MenuItem.SelectionBackgroundColor", ACCENT_LINE);
  put("MenuItem.SelectionForegroundColor", Color { 0x03, 0x24, 0x3D });
  put("MenuBar.BackgroundColor", ACCENT_FACE);
  put("MenuBar.ForegroundColor", ACCENT_TEXT);
  // The status bar's face and its message severity colors: the bar sits on the
  // system menu face, and each severity has a color that reads on it. A theme
  // may override every key.
  put("StatusBar.BackgroundColor", menu.value_or(Color { 0xC0, 0xC0, 0xC0 }));
  put("StatusBar.ForegroundColor", menuText.value_or(BLACK_COLOR));
  put("StatusBar.InfoForegroundColor", BLUE_COLOR);
  put("StatusBar.WarnForegroundColor", Color { 0x9A, 0x67, 0x00 });
  put("StatusBar.ErrorForegroundColor", RED_COLOR);
  put("PopupMenu.BackgroundColor", ACCENT_FACE);
  put("PopupMenu.ForegroundColor", ACCENT_TEXT);
  // The combo box's dropdown has its own keys so a theme can style it apart
  // from a standalone popup menu (see ComboBoxPopupUI); the defaults keep the
  // system menu face, not the menu accent.
  put("Popup.BackgroundColor", menu.value_or(Color { 0xC0, 0xC0, 0xC0 }));
  put("Popup.ForegroundColor", menuText.value_or(BLACK_COLOR));
  put("MenuItem.BackgroundColor", ACCENT_FACE);
  put("MenuItem.ForegroundColor", ACCENT_TEXT);
  put("MenuItem.DisabledForegroundColor", ACCENT_MUTED);
  put("MenuItem.AcceleratorForegroundColor", ACCENT_LINE);

  // A list (the combo box's dropdown included) sits on the menu face, selects
  // a row with the text-highlight pair and keeps one cell beside its text.
  put("List.BackgroundColor", menu.value_or(Color { 0xC0, 0xC0, 0xC0 }));
  put("List.ForegroundColor", menuText.value_or(BLACK_COLOR));
  put("List.SelectionBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
  put("List.SelectionForegroundColor", textHighlightText.value_or(WHITE_COLOR));
  put("List.Margin", make_resource<Insets>(0, 1, 0, 1));

  // A panel's foreground is what its custom-painted children inherit; the
  // background stays unset unless a theme or the program gives the panel a
  // face of its own (a demo's control panel does).
  put("Panel.BackgroundColor", std::optional<Color> { });
  put("Panel.ForegroundColor", std::optional<Color> { BLACK_COLOR });

  auto zero_insets = make_resource<Insets>(0, 0, 0, 0);
  auto two_insets = make_resource<Insets>(2, 2, 2, 2);
  auto three_insets = make_resource<Insets>(3, 3, 3, 3);

  auto margin_border = BorderFactory { [this] {
    return make_shared_resource<laf::MarginBorder>();
  } };

  auto etched_border = BorderFactory { [this] {
    return make_shared_resource<EtchedBorder>();
  } };

  auto lowered_bevel_border = BorderFactory { [this] {
    return make_shared_resource<BevelBorder>(BevelBorder::LOWERED);
  } };

  auto black_line_border = BorderFactory { [this] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, BLACK_COLOR);
  } };

  // The dialog's frame is one character cell thick: a double-line box in the
  // window accent around the dialog's face (and its shadow) is what a window
  // reads as. The pixel backend draws the same double line in pixels (see
  // SixelTheme).
  auto dialog_border = BorderFactory { [this] {
    return make_shared_resource<LineBorder>(Stroke::DOUBLE, ACCENT_LINE, ACCENT_FACE);
  } };

  // The popup menus take the accent's line for their one-cell box; the combo
  // box drop-down, the tooltip and the color chooser keep the system window
  // border: they are not part of the menu accent.
  auto popup_menu_border = BorderFactory { [this] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, ACCENT_LINE);
  } };
  auto popup_border = BorderFactory { [this, windowBorder] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, windowBorder);
  } };
  put("PopupMenu.Border", popup_menu_border);
  put("Popup.Border", popup_border);

  // The tooltip: the system info face and text, a box like the popup menus,
  // and one cell beside the text. The pixel theme keeps the box and widens
  // the margin (see SixelTheme).
  put("ToolTip.BackgroundColor", info.value_or(Color { 0xE0, 0xE0, 0x00 }));
  put("ToolTip.ForegroundColor", infoText.value_or(BLACK_COLOR));
  put("ToolTip.Border", popup_border);
  put("ToolTip.Margin", make_resource<Insets>(0, 1, 0, 1));

  auto focusCellHighlightBorder = BorderFactory { [this] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, YELLOW_COLOR);
  } };

  auto noFocusBorder = make_shared_resource<EmptyBorder>(1, 1, 1, 1);

  auto tableHeaderBorder = BorderFactory { [this] {
    return make_shared_resource<BevelBorder>( //
        BevelBorder::RAISED, //
        get_color(SystemColorKeys::CONTROL_LT_HIGHLIGHT), //
        get_color(SystemColorKeys::CONTROL), //
        get_color(SystemColorKeys::CONTROL_DK_SHADOW), //
        get_color(SystemColorKeys::CONTROL_SHADOW));
  } };

  auto button_border = BorderFactory { [this] {
    return make_shared_resource<laf::ButtonBorder>( //
        get_color(SystemColorKeys::CONTROL_SHADOW), //
        get_color(SystemColorKeys::CONTROL_DK_SHADOW), //
        get_color(SystemColorKeys::CONTROL_HIGHLIGHT), //
        get_color(SystemColorKeys::CONTROL_LT_HIGHLIGHT), //
        // A character cell is one row tall: the text outline is the two
        // bracket columns beside the label ([ label ] or { label } for the
        // default button), not a box. The pixel backends keep the box (see
        // SixelTheme).
        laf::ButtonBorder::Shape::EDGES);
  } };

  put("Button.Border", button_border);

  // The button family's padding inside its bezel: the "Button.Margin" theme
  // property (one cell around the label is the character-cell equivalent of a
  // wide pixel margin). The check box and radio button kinds have no bezel --
  // their label follows the indicator's own gap column -- so they take no
  // margin.
  put("Button.Margin", make_resource<Insets>(0, 1, 0, 1));
  put("ToggleButton.Margin", make_resource<Insets>(0, 1, 0, 1));

  // The button family defaults. Every button kind installs its
  // background/foreground from its own prefix, so a program can restyle one
  // kind ("CheckBox.BackgroundColor") without touching the others; the
  // defaults all share the system control colors.
  put("ToggleButton.Border", button_border);
  for (auto &&prefix : { "Button", "ToggleButton", "CheckBox", "RadioButton", "ComboBox", "Switch", "DropDownButton" }) {
    put(std::string(prefix) + ".BackgroundColor", control);
    put(std::string(prefix) + ".ForegroundColor", controlText);
    put(std::string(prefix) + ".DisabledForegroundColor", textInactiveText.value_or(GRAY_COLOR));
  }

  // The focused button's face: what the character-cell outline paints the
  // whole face (the brackets and the label) with while the button holds the
  // focus. Only the kinds that wear the bracket border take a focus face; the
  // pixel theme clears these keys (see SixelTheme).
  for (auto &&prefix : { "Button", "ToggleButton" }) {
    put(std::string(prefix) + ".FocusBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
    put(std::string(prefix) + ".FocusForegroundColor", textHighlightText.value_or(WHITE_COLOR));
  }

  // The combo box reserves one cell around its field; the check box and radio
  // button labels sit directly next to their indicator.
  put("ComboBox.Margin", make_resource<Insets>(0, 1, 0, 1));

  // The switch (see Switch): the track the thumb slides along. The track is a
  // mid gray while the switch is off and takes the text selection color when
  // it is on, so the state reads at a glance; the thumb stays light against
  // either. The track spans three cells between its two rounded ends.
  put("Switch.TrackColor", controlShadow.value_or(Color { 0xA0, 0xA0, 0xA0 }));
  put("Switch.TrackSelectedColor", textHighlight.value_or(Color { 0, 0, 0x80 }));
  put("Switch.ThumbColor", controlLtHighlight.value_or(WHITE_COLOR));
  put("Switch.TrackWidth", 3);
  put("Switch.Margin", make_resource<Insets>(0, 1, 0, 1));

  // The attention flash any window can run (see Window::flash): while it
  // pulses the window's colors shift towards FlashColor by FlashOpacity;
  // FlashPeriod is the milliseconds per phase and FlashPulses the lit pulses.
  // A Dialog block may override them for dialogs alone.
  put("Window.FlashColor", textHighlight.value_or(Color { 0, 0, 0x80 }));
  put("Window.FlashOpacity", 0.35);
  put("Window.FlashPeriod", 100);
  put("Window.FlashPulses", 2);

  // The dialogs: an opaque face on the system control colors and a double-line
  // box, so a dialog reads as a window of its own over the frame it shades
  // (the theme defines "Dialog.Shadow" below). The layout keeps the content
  // inside the border: the dialog's insets are the border's (see
  // Window::get_insets), which the root pane empties its panes into.
  put("Dialog.BackgroundColor", control);
  put("Dialog.ForegroundColor", controlText);
  put("Dialog.Border", dialog_border);
  // The color chooser pane: an opaque face framed like a popup, so it covers
  // the editor under its popup and reads as a view of its own in a dialog.
  put("ColorChooser.BackgroundColor", control);
  put("ColorChooser.ForegroundColor", controlText);
  put("ColorChooser.Border", popup_border);
  // The gap between the standard buttons: a unit-less spacing scale (NARROW,
  // MEDIUM, WIDE) resolved against the glyph cell, so the same theme value
  // reads as cells on the text screen and as pixels on the graphic one.
  put("Dialog.ButtonGap", std::string("MEDIUM"));

  // A frame's face: the surface its content sits on. Without it the frame is
  // transparent, and a shadow over cells the program never painted has no
  // color to blend against when the terminal does not report its own.
  put("Frame.BackgroundColor", control);
  put("Frame.ForegroundColor", controlText);
  // The built-in frame edge is a double line; a theme that names a
  // Frame.Border replaces it. The factory returns shared_ptr<Border> because
  // Theme::get_lazy looks the value up by that exact type. The border is
  // installed on the root pane (see RootPane::install_decoration), where the
  // chrome's title strip shares the top row.
  put("Frame.Border", BorderFactory { [this] {
    return make_shared_resource<LineBorder>(Stroke::DOUBLE, ACCENT_LINE, ACCENT_FACE);
  } });

  // The window chrome (see RootPaneUI): the title strip's metrics and colors,
  // the close and maximize controls and the bottom-right grow grip. Every
  // glyph, color and spacing the chrome draws is a theme value; the title font
  // is "RootPane.Title.Font" with the window font as the fallback when a theme
  // leaves it unset.
  auto symbol_text = [](Char const &symbol) {
    return std::string(std::string_view(symbol));
  };
  auto bracketed = [&symbol_text](Char const &symbol) {
    return "[" + symbol_text(symbol) + "]";
  };
  put("RootPane.Title.Height", 1);
  put("RootPane.Title.Alignment", std::string("CENTER"));
  put("RootPane.Title.Padding", std::string("NARROW"));
  put("RootPane.Title.Fill", false);
  put("RootPane.Title.BackgroundColor", std::optional<Color> { ACCENT_FACE });
  put("RootPane.Title.ForegroundColor", std::optional<Color> { ACCENT_TEXT });
  put("RootPane.Control.Padding", std::string("NONE"));
  put("RootPane.Control.Gap", std::string("NONE"));
  put("RootPane.Close.Glyph", bracketed(Symbols::MULTIPLICATION_SIGN));
  put("RootPane.Close.BackgroundColor", std::optional<Color> { });
  put("RootPane.Close.ForegroundColor", std::optional<Color> { });
  put("RootPane.Close.PressedBackgroundColor", std::optional<Color> { });
  put("RootPane.Close.PressedForegroundColor", std::optional<Color> { });
  put("RootPane.Maximize.Glyph", bracketed(Symbols::ARROW_UP));
  put("RootPane.Maximize.RestoreGlyph", bracketed(Symbols::ARROW_DOWN));
  put("RootPane.Maximize.BackgroundColor", std::optional<Color> { });
  put("RootPane.Maximize.ForegroundColor", std::optional<Color> { });
  put("RootPane.Maximize.PressedBackgroundColor", std::optional<Color> { });
  put("RootPane.Maximize.PressedForegroundColor", std::optional<Color> { });
  put("RootPane.Grip.Glyph", symbol_text(Symbols::UP_AND_LEFT_LIGHT));
  put("RootPane.Grip.BackgroundColor", std::optional<Color> { });
  put("RootPane.Grip.ForegroundColor", std::optional<Color> { });

  // Drop shadows (see Shadow): the floating windows -- a popup menu (a menu
  // bar's dropdown and every submenu), a combo box dropdown, a dialog and a
  // tooltip -- darken the cells beneath their right and bottom edge by half,
  // so they read as sitting above the window below. A frame fills the screen
  // and casts none; its key exists so a look-and-feel can shade a frame that
  // does not cover the whole screen. The global switch turns them all off.
  auto popup_shadow = make_resource<Shadow>(BLACK_COLOR, 0.5, Point { 2, 1 });
  put("Shadow.Enabled", true);
  put("PopupMenu.Shadow", popup_shadow);
  put("ComboBox.Popup.Shadow", popup_shadow);
  put("Dialog.Shadow", popup_shadow);
  put("ToolTip.Shadow", popup_shadow);
  put("PopupWindow.Shadow", popup_shadow);

  // The text field's defaults: a field paints the system window colors and its
  // selection the system text-highlight pair; the margin is the one cell
  // "TextField.Margin" reserves around the text (the editable combo's editor
  // shares it through the key's default).
  put("TextField.BackgroundColor", window);
  put("TextField.ForegroundColor", textText);
  put("TextField.SelectionBackgroundColor", textHighlight);
  put("TextField.SelectionForegroundColor", textHighlightText);
  // The hint an empty field shows is quieter than its content.
  put("TextField.PlaceholderColor", textInactiveText.value_or(GRAY_COLOR));
  put("TextField.Margin", make_resource<Insets>(0, 1, 0, 1));

  // The text area's defaults: the near-black the viewport shows, so the cells
  // beside a short row and the area's own cells read as one surface (a
  // one-unit difference made every width growth repaint the exposed column).
  // The selection, the search match and the occurrence highlight are bands of
  // their own; the occurrence band is deliberately quieter than the match's
  // orange so the current hit stands out among the occurrences.
  put("TextArea.BackgroundColor", std::optional<Color> { Color { 12, 12, 16 } });
  put("TextArea.ForegroundColor", std::optional<Color> { Color { 190, 196, 205 } });
  put("TextArea.SelectionBackgroundColor", Color { 44, 62, 102 });
  put("TextArea.MatchBackgroundColor", Color { 96, 62, 20 });
  put("TextArea.OccurrenceBackgroundColor", Color { 70, 56, 26 });
  put("TextArea.MessageForegroundColor", Color { 240, 200, 90 });
  // The hint an empty area shows is quieter than its content.
  put("TextArea.PlaceholderForegroundColor", textInactiveText.value_or(GRAY_COLOR));

  // The tree's rows sit on the window colors and its selection on the text
  // highlight pair; the guide lines use the dim control shadow so they stay
  // visible without competing with the labels.
  put("Tree.BackgroundColor", window);            // already an std::optional<Color>
  put("Tree.ForegroundColor", textText);          // already an std::optional<Color>
  put("Tree.SelectionBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
  put("Tree.SelectionForegroundColor", textHighlightText.value_or(WHITE_COLOR));
  // The selected row keeps a quieter band while another component holds the
  // keyboard focus, so the active page stays readable without reading as the
  // focused selection.
  put("Tree.InactiveSelectionBackgroundColor", control.value_or(Color { 192, 192, 192 }));
  put("Tree.InactiveSelectionForegroundColor", textText.value_or(BLACK_COLOR));
  put("Tree.HashColor", controlDkShadow.value_or(GRAY_COLOR));

  // The table's rows sit on the window colors and its selection on the text
  // highlight pair. The header gets its own control-colored band so it reads
  // as fixed while the rows scroll under it; its focused column and the sort
  // direction use the same highlight pair as the selection.
  put("Table.BackgroundColor", window);
  put("Table.ForegroundColor", textText);
  // The alternate rows take a quiet tint of the text color over the window
  // face, so the stripe follows whatever palette the system colors describe.
  // A theme can replace it with a role color or clear it to turn striping off.
  auto alternate_row_background = [&] {
    auto base = window.value_or(WHITE_COLOR);
    auto ink = textText.value_or(contrasting_foreground(base));
    auto mix = [](int first, int second) {
      return (first * 11 + second) / 12;
    };
    auto color = Color { mix(base.red(), ink.red()), mix(base.green(), ink.green()), mix(base.blue(), ink.blue()) };
    if (color == base) {
      color = is_dark(base) ? base.brighter() : base.darker();
    }
    return color;
  }();
  put("Table.AlternateRowBackgroundColor", alternate_row_background);
  put("Table.SelectionBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
  put("Table.SelectionForegroundColor", textHighlightText.value_or(WHITE_COLOR));
  put("Table.HeaderBackgroundColor", control.value_or(Color { 0xC0, 0xC0, 0xC0 }));
  put("Table.HeaderForegroundColor", controlText.value_or(BLACK_COLOR));
  put("Table.HeaderFocusBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
  put("Table.HeaderFocusForegroundColor", textHighlightText.value_or(WHITE_COLOR));
  auto grid_line = BorderFactory { [this, controlDkShadow] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, controlDkShadow);
  } };
  put("Table.Grid.Vertical", grid_line);
  put("Table.Grid.Horizontal", grid_line);
  put("Table.ShowVerticalLines", true);
  put("Table.ShowHorizontalLines", false);

  // The split pane's face shows behind its children and in the divider band;
  // the divider is a line the layout measures from the theme, like a border.
  // The foreground colors the one-touch arrows.
  put("SplitPane.BackgroundColor", control.value_or(Color { 0xC0, 0xC0, 0xC0 }));
  put("SplitPane.ForegroundColor", controlDkShadow.value_or(GRAY_COLOR));
  auto split_divider = BorderFactory { [this, controlDkShadow] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, controlDkShadow);
  } };
  put("SplitPane.Divider", split_divider);

  // A SplitPane pane defaults to one single-line border used in both states;
  // only its color changes while the pane contains the focus. The line alone
  // frames the pane, with the split's face in the band; the title band shares
  // that face and breaks the line.
  auto pane_border = BorderFactory { [this, controlDkShadow] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, controlDkShadow);
  } };
  put("SplitPane.Pane.Border", pane_border);
  put("SplitPane.Pane.FocusedColor", textHighlight.value_or(BLUE_COLOR));
  put("SplitPane.Pane.TitleAlignment", std::string("LEFT"));
  put("SplitPane.Pane.TitleForegroundColor", textInactiveText.value_or(GRAY_COLOR));
  put("SplitPane.Pane.FocusedTitleForegroundColor", textText.value_or(BLACK_COLOR));
  put("SplitPane.Pane.TitleBackgroundColor", control);
  put("SplitPane.Pane.FocusedTitleBackgroundColor", control);

  // The tabbed pane: the window face, unselected tabs on the control face,
  // the selected tab on the text-highlight pair, and a one-cell side margin
  // inside each tab. A disabled tab keeps its face and dims its title.
  put("TabbedPane.BackgroundColor", window.value_or(WHITE_COLOR));
  put("TabbedPane.ForegroundColor", textText.value_or(BLACK_COLOR));
  put("TabbedPane.Tab.BackgroundColor", control.value_or(Color { 0xC0, 0xC0, 0xC0 }));
  put("TabbedPane.Tab.ForegroundColor", textInactiveText.value_or(GRAY_COLOR));
  put("TabbedPane.Tab.SelectedBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
  put("TabbedPane.Tab.SelectedForegroundColor", textHighlightText.value_or(WHITE_COLOR));
  put("TabbedPane.Tab.DisabledForegroundColor", controlDkShadow.value_or(GRAY_COLOR));
  put("TabbedPane.Tab.Alignment", std::string("CENTER"));
  put("TabbedPane.Tab.Margin", make_resource<Insets>(0, 1, 0, 1));

  // The Markdown view's face follows the window colors; links take the text
  // highlight, code spans the control face and decorations the dim control
  // shadow. Image.MaxHeight caps one image in text rows (the pixel backend
  // scales the same row height). Markdown is program data, so none of its
  // texts goes through Messages.
  put("MarkdownView.BackgroundColor", window);
  put("MarkdownView.ForegroundColor", textText);
  put("MarkdownView.HeadingForegroundColor", textText.value_or(WHITE_COLOR));
  put("MarkdownView.LinkForegroundColor", textHighlight.value_or(Color { 0, 0, 255 }));
  put("MarkdownView.CodeBackgroundColor", control.value_or(Color { 64, 64, 64 }));
  put("MarkdownView.CodeForegroundColor", textText.value_or(WHITE_COLOR));
  put("MarkdownView.MarkerForegroundColor", textInactiveText.value_or(GRAY_COLOR));
  put("MarkdownView.RuleColor", controlDkShadow.value_or(GRAY_COLOR));
  put("MarkdownView.SelectionBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
  put("MarkdownView.SelectionForegroundColor", textHighlightText.value_or(WHITE_COLOR));

  // The document column, its block gaps and the quote bubble's padding are
  // measured in cells/rows: the layout multiplies them by the backend's cell
  // size, so one theme value reads the same on text and sixel. A zero content
  // width fills the viewport; zero padding keeps the quote's one-cell air
  // beside the bar.
  put("MarkdownView.ContentWidth", 0);
  put("MarkdownView.ContentAlignment", std::string("LEFT"));
  put("MarkdownView.BlockSpacing", 1);
  put("MarkdownView.QuotePadding", make_resource<Insets>(0, 0, 0, 0));

  // A quote bar is a rule: its stroke decides the room it takes and the color
  // its cells. The image carries a line border of its own, and an image block
  // may cap its height in rows (0 is unlimited).
  put("MarkdownView.QuoteBar.Stroke", std::string("HEAVY"));
  put("MarkdownView.QuoteBar.Color", controlDkShadow.value_or(GRAY_COLOR));

  // The callout accents: a title and gutter per GitHub kind, with the body
  // inheriting the quote and class colors. The five are fixed so a bare theme
  // styles every kind without a theme file.
  struct CalloutDefault {
    char const *kind;
    Color color;
  };
  constexpr CalloutDefault callout_defaults[] = {
      { "NOTE", Color { 0, 0, 128 } },
      { "TIP", Color { 0x2E, 0x7D, 0x32 } },
      { "IMPORTANT", Color { 0x6A, 0x1B, 0x9A } },
      { "WARNING", Color { 0x9A, 0x67, 0x00 } },
      { "CAUTION", Color { 0xB3, 0x26, 0x1E } },
  };
  for (auto const &callout : callout_defaults) {
    auto color = std::string_view(callout.kind) == "NOTE" ? textHighlight.value_or(callout.color) : callout.color;
    auto prefix = std::string { "MarkdownView.Callout." } + callout.kind + '.';
    put(prefix + "BarColor", color);
    put(prefix + "TitleForegroundColor", color);
  }
  auto image_border = BorderFactory { [this, controlDkShadow] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, controlDkShadow);
  } };
  put("MarkdownView.Image.Border", image_border);
  put("MarkdownView.Image.MaxHeight", 20);

  // An embed block's box: a single-line border, a caption row with the
  // optional title and the maximize/restore glyph. The caption uses the text
  // palette's control face and the glyphs match the window chrome's arrows.
  auto embed_border = BorderFactory { [this, controlDkShadow] {
    return make_shared_resource<LineBorder>(Stroke::LIGHT, controlDkShadow);
  } };
  put("EmbedView.Border", embed_border);
  put("EmbedView.Caption.ForegroundColor", textText.value_or(WHITE_COLOR));
  put("EmbedView.Caption.BackgroundColor", control.value_or(Color { 0xC0, 0xC0, 0xC0 }));
  put("EmbedView.MaximizeGlyph", bracketed(Symbols::ARROW_UP));
  put("EmbedView.RestoreGlyph", bracketed(Symbols::ARROW_DOWN));

  // The heading levels: the text backend distinguishes them through the font
  // style, the underline and capitals; the pixel theme adds a font size per
  // level (see SixelTheme). A level's keys live under MarkdownView.Heading<N>,
  // nested in the MarkdownView block of a theme file.
  struct HeadingDefault {
    char const *style;
    char const *underline;
    bool caps;
  };
  constexpr HeadingDefault heading_defaults[] = {
      { "BOLD", "DOUBLE", true },
      { "BOLD", "SINGLE", true },
      { "BOLD", "SINGLE", false },
      { "BOLD", "NONE", false },
      { "ITALIC", "SINGLE", false },
      { "ITALIC", "NONE", false },
  };
  for (auto level = 1; level <= 6; ++level) {
    auto prefix = std::string { "MarkdownView.Heading" } + std::to_string(level) + '.';
    auto const &defaults = heading_defaults[level - 1];
    put(prefix + "Font.Style", std::string(defaults.style));
    put(prefix + "Underline", std::string(defaults.underline));
    put(prefix + "Caps", defaults.caps);
    put(prefix + "MarginBefore", 0);
    put(prefix + "MarginAfter", 0);
  }

  // The syntax token palettes: a component resolves Syntax.<kind>.* inside its
  // own block (SyntaxStyle). The Markdown view's built-in face is light and the
  // text area's near-black, so each gets the palette its surface reads on; a
  // kind with no colour keeps the component's foreground, and a token font
  // contributes only its style, never a size that would break the metrics.
  struct TokenDefault {
    char const *kind;
    Color color;
  };
  constexpr TokenDefault markdown_tokens[] = {
      { "Keyword", Color { 0x00, 0x00, 0xFF } },
      { "Type", Color { 0x26, 0x7F, 0x99 } },
      { "Namespace", Color { 0x6F, 0x42, 0xC1 } },
      { "Function", Color { 0x79, 0x5E, 0x26 } },
      { "MemberFunction", Color { 0x0F, 0x7B, 0x6C } },
      { "MemberData", Color { 0x00, 0x10, 0x80 } },
      { "Constant", Color { 0x00, 0x70, 0xC1 } },
      { "String", Color { 0xA3, 0x15, 0x15 } },
      { "Number", Color { 0x09, 0x86, 0x58 } },
      { "Comment", Color { 0x6A, 0x73, 0x7D } },
      { "Preprocessor", Color { 0xAF, 0x00, 0xDB } },
  };
  constexpr TokenDefault text_area_tokens[] = {
      { "Keyword", Color { 0x56, 0x9C, 0xD6 } },
      { "Type", Color { 0x4E, 0xC9, 0xB0 } },
      { "Namespace", Color { 0xC5, 0x86, 0xC0 } },
      { "Function", Color { 0xDC, 0xDC, 0xAA } },
      { "MemberFunction", Color { 0xDC, 0xDC, 0xAA } },
      { "MemberData", Color { 0x9C, 0xDC, 0xFE } },
      { "Constant", Color { 0x4F, 0xC1, 0xFF } },
      { "String", Color { 0xCE, 0x91, 0x78 } },
      { "Number", Color { 0xB5, 0xCE, 0xA8 } },
      { "Comment", Color { 0x6A, 0x99, 0x55 } },
      { "Preprocessor", Color { 0xC5, 0x86, 0xC0 } },
  };
  auto put_tokens = [this](std::string_view prefix, auto const &tokens) {
    for (auto const &token : tokens) {
      put(std::string(prefix) + "Syntax." + token.kind + ".ForegroundColor", token.color);
    }
    put(std::string(prefix) + "Syntax.Comment.Font.Style", std::string("ITALIC"));
    put(std::string(prefix) + "Syntax.Keyword.Font.Style", std::string("BOLD"));
  };
  put_tokens("MarkdownView.", markdown_tokens);
  put_tokens("TextArea.", text_area_tokens);

  // The scroll bar's track and arrow cells sit on the background; the thumb
  // is painted in the foreground.
  put("ScrollBar.BackgroundColor", Color { 42, 44, 52 });
  put("ScrollBar.ForegroundColor", Color { 150, 150, 158 });

  // The cells a view leaves uncovered take the text area's near-black face,
  // so the area's own cells and the exposed column read as one surface. A
  // theme or a program may override the key to paint the exposed cells in the
  // view's own color instead.
  put("Viewport.BackgroundColor", Color { 12, 12, 16 });

  // The slider paints its track as a quiet line and its thumb as the text
  // color, so the value reads against either a light or a dark face.
  put("Slider.TrackColor", Color { 150, 150, 158 });
  put("Slider.ThumbColor", Color { 0, 0, 0 });

  // The level bar's track stays quiet and its level takes the positive color,
  // so the meter reads on either a light or a dark face.
  put("LevelBar.TrackColor", Color { 200, 200, 200 });
  put("LevelBar.LevelColor", Color { 0, 160, 0 });

  // The progress bar: a quiet track, an accent fill, and a string that reads
  // over either side of the fill boundary.
  put("ProgressBar.TrackColor", Color { 200, 200, 200 });
  put("ProgressBar.FillColor", BLUE_COLOR);
  put("ProgressBar.TextColor", BLACK_COLOR);
  put("ProgressBar.FilledTextColor", WHITE_COLOR);

  // The signal wave: a scrolling bar waveform whose height is the level. The
  // state colors paint the bars (LIVE, MUTED, IDLE); the metrics are in text
  // cells and the sixel delegate scales them by its cell size.
  put("SignalWave.BackgroundColor", window.value_or(Color { 0, 0, 0 }));
  put("SignalWave.ForegroundColor", textText.value_or(BLACK_COLOR));
  put("SignalWave.ActiveColor", Color { 0, 160, 0 });
  put("SignalWave.MutedColor", Color { 0x9A, 0x67, 0x00 });
  put("SignalWave.IdleColor", Color { 128, 128, 128 });
  put("SignalWave.Style", std::string("BRAILLE"));
  put("SignalWave.Height", 5);
  put("SignalWave.ScrollSpeed", 8);

  // The graph view: node boxes, orthogonal edges, the ellipsis accent of a
  // shortened label, the hover overlay and the per-node palette. The scene is
  // in grid units; the sixel delegate scales it by its cell metrics.
  put("GraphView.BackgroundColor", window.value_or(Color { 255, 255, 255 }));
  put("GraphView.ForegroundColor", textText.value_or(BLACK_COLOR));
  put("GraphView.Node.BorderColor", textText.value_or(BLACK_COLOR));
  put("GraphView.Node.BackgroundColor", window.value_or(Color { 255, 255, 255 }));
  put("GraphView.Node.ForegroundColor", textText.value_or(BLACK_COLOR));
  put("GraphView.Edge.Color", Color { 0xC9, 0xC9, 0xCA });
  put("GraphView.Edge.OverlapColor", GRAY_COLOR);
  put("GraphView.Edge.LabelBackgroundColor", window.value_or(Color { 255, 255, 255 }));
  put("GraphView.EllipsisColor", Color { 0x9A, 0x67, 0x00 });
  put("GraphView.Hover.BackgroundColor", Color { 0xFF, 0xE8, 0xB0 });
  put("GraphView.Hover.BorderColor", Color { 0x9A, 0x67, 0x00 });
  put("GraphView.SelectionBackgroundColor", textHighlight.value_or(Color { 0, 0, 128 }));
  put("GraphView.SelectionForegroundColor", textHighlightText.value_or(WHITE_COLOR));
  put("GraphView.Highlight.Node.BorderStroke", std::string("DOUBLE"));
  put("GraphView.Highlight.Node.BorderColor", std::optional<Color> { });
  put("GraphView.Highlight.Node.BackgroundColor", std::optional<Color> { });
  put("GraphView.Highlight.Node.ForegroundColor", std::optional<Color> { });
  put("GraphView.Highlight.Edge.Stroke", std::string("HEAVY"));
  put("GraphView.Highlight.Edge.Color", std::optional<Color> { });
  put("GraphView.Highlight.Edge.LabelBackgroundColor", std::optional<Color> { });
  put("GraphView.Highlight.Edge.LabelForegroundColor", std::optional<Color> { });
  put("GraphView.Highlight.DimUnhighlighted", false);
  put("GraphView.Highlight.DimColor", GRAY_COLOR);
  put("GraphView.Cluster.BackgroundColor", Color { 0xEB, 0xEB, 0xEC });
  put("GraphView.Cluster.BorderColor", Color { 0xDF, 0xDF, 0xE0 });
  put("GraphView.Cluster.ForegroundColor", textText.value_or(BLACK_COLOR));
  constexpr Color graph_palette[] = {
      Color { 0x5C, 0x78, 0xE2 }, Color { 0x98, 0x4E, 0xA5 }, Color { 0xAD, 0x6E, 0x26 }, Color { 0xA3, 0x49, 0xAB },
      Color { 0x3A, 0x82, 0xB7 }, Color { 0x3F, 0x7F, 0x5F }, Color { 0x9C, 0x4A, 0x63 }, Color { 0x3A, 0x72, 0x7B },
  };
  for (auto i = 0; i < int(std::size(graph_palette)); ++i) {
    put("GraphView.PaletteColor" + std::to_string(i + 1), graph_palette[i]);
  }

  // The mermaid diagram scenes (the tui++mermaid plugin's DiagramView): boxes,
  // connectors, frames, notes, bars and the chart palette. The scene paints
  // on the face of the document it is embedded in, so its colors fall back to
  // the view's own face rather than naming a BackgroundColor/ForegroundColor.
  put("DiagramView.Box.BorderColor", textText.value_or(BLACK_COLOR));
  put("DiagramView.Line.Color", textText.value_or(BLACK_COLOR));
  put("DiagramView.Frame.BorderColor", Color { 0xC9, 0xC9, 0xCA });
  put("DiagramView.Frame.TitleBackgroundColor", Color { 0xEB, 0xEB, 0xEC });
  put("DiagramView.Lifeline.Color", Color { 0x9A, 0x9A, 0x9A });
  put("DiagramView.Note.BorderColor", Color { 0xD8, 0xD8, 0xD8 });
  put("DiagramView.Note.BackgroundColor", Color { 0xE8, 0xE8, 0xE8 });
  put("DiagramView.Activation.BackgroundColor", Color { 0xE6, 0xE6, 0xE6 });
  put("DiagramView.Activation.BorderColor", Color { 0xC9, 0xC9, 0xCA });
  put("DiagramView.Bar.Color", textHighlight.value_or(Color { 0, 0, 128 }));
  put("DiagramView.Bar.SecondaryColor", controlDkShadow.value_or(GRAY_COLOR));
  put("DiagramView.Grid.Color", Color { 0x32, 0x32, 0x32 });
  put("DiagramView.Axis.Color", Color { 0x55, 0x56, 0x59 });
  put("DiagramView.Pie.BorderColor", Color { 0xC9, 0xC9, 0xCA });
  // The diagram palette: the border color of each participant or bar, with
  // palette fills derived as a light tint of the document face.
  constexpr Color diagram_palette[] = {
      Color { 0x98, 0x4E, 0xA5 }, Color { 0x5C, 0x78, 0xE2 }, Color { 0xD5, 0xB1, 0x20 }, Color { 0xE8, 0xA1, 0x5C },
      Color { 0xD9, 0x6C, 0x7C }, Color { 0x5F, 0xB3, 0xC4 }, Color { 0x9B, 0x7A, 0xD0 }, Color { 0xC9, 0xA2, 0x4D },
  };
  for (auto i = 0; i < int(std::size(diagram_palette)); ++i) {
    put("DiagramView.PaletteColor" + std::to_string(i + 1), diagram_palette[i]);
  }

//  put( { { "MenuItem.border", margin_border } });
//
//  auto border = get_border("MenuItem.border");

}

}
