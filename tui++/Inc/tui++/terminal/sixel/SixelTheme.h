#pragma once

#include <tui++/terminal/text/TextTheme.h>

#include <tui++/border/LineBorder.h>

#include <tui++/Dimension.h>
#include <tui++/Font.h>
#include <tui++/terminal/sixel/SixelCell.h>
#include <tui++/terminal/sixel/SixelFont.h>
#include <tui++/terminal/sixel/SixelTextMetrics.h>
#include <tui++/lookandfeel/SystemColorKeys.h>
#include <tui++/lookandfeel/basic/ButtonBorder.h>

#include <tui++/Insets.h>
#include <tui++/Shadow.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace tui {

// Theme installed alongside the "sixel" (sixel) terminal. It shares the
// text theme's color and border defaults; the pixel-level differences in
// component sizing and layout live in SixelLookAndFeel and its UI delegates.
// The cell size is part of the theme's input: the font, the menu insets and
// the other cell-derived pixel metrics scale with it. The theme also owns the
// raster font and text metrics derived from those values, so a theme selected
// for a preview carries its own font while the installed theme keeps its own.
class SixelTheme: public TextTheme {
public:
  // A theme asks the look-and-feel for its raster font, so themes with the
  // same antialiasing and stem darkening share one glyph cache.
  using GlyphFontProvider = std::function<std::shared_ptr<SixelFont>(int levels, int stem_darkening)>;

private:
  Dimension cell_size;
  GlyphFontProvider glyph_font_provider;
  std::shared_ptr<SixelFont> glyph_font;
  std::shared_ptr<TextMetrics> text_metrics;

public:
  explicit SixelTheme(Dimension cell_size = Dimension { SIXEL_CELL_WIDTH, SIXEL_CELL_HEIGHT }, GlyphFontProvider glyph_font_provider = { }) :
      cell_size(cell_size),
      glyph_font_provider(std::move(glyph_font_provider)) {
  }

  std::shared_ptr<TextMetrics> get_text_metrics() const {
    return this->text_metrics;
  }

  std::shared_ptr<SixelFont> get_glyph_font() const {
    return this->glyph_font;
  }

protected:
  virtual void init() override {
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

    // Menu labels keep the text layout's one-cell gap instead of the text
    // theme's cell count: at the sixel cell size a flat pixel margin leaves
    // neighbouring menu-bar labels almost touching.
    auto const menu_margin = make_resource<Insets>(2, this->cell_size.width, 2, this->cell_size.width);
    put("MenuItem.Margin", menu_margin);
    put("Menu.Margin", menu_margin);
    put("ComboBox.Margin", make_resource<Insets>(2, 2, 2, 2));
    put("PopupMenuSeparator.Margin", make_resource<Insets>(2, 2, 2, 2));
    put("ToolTip.Margin", make_resource<Insets>(2, 4, 2, 4));

    // The button family's padding is one cell in the text theme; here that is
    // one pixel and the label sits against the bezel. A pixel margin (half a
    // cell sideways) and a half-cell icon gap give the button its box back.
    auto const button_margin = make_resource<Insets>(2, this->cell_size.width / 2, 2, this->cell_size.width / 2);
    put("Button.Margin", button_margin);
    put("ToggleButton.Margin", button_margin);
    // The component property is unsigned; a plain int would not be found.
    put("Button.IconTextGap", unsigned(this->cell_size.width / 2));
    put("ToggleButton.IconTextGap", unsigned(this->cell_size.width / 2));

    // Antialiasing shades per glyph: every shade is a blend color the sixel
    // encoder must put in a band's palette. 0 draws hard-edged text.
    put("TextAntialiasing", 16);

    // The outline face's stems are ~1-2 px at the 16 px advance and lose
    // weight to antialiasing; darkening the partial coverage gives the text
    // the weight the terminal's hinted cell font has (0..100 percent).
    put("TextStemDarkening", 50);

    // The Markdown quote bar is a one-pixel rule on the pixel screen; its
    // stroke decides the width the layout reserves.
    put("MarkdownView.QuoteBar.Stroke", std::string("LIGHT"));

    // The color of a pixel no window paints, when the terminal does not report
    // its own background (OSC 11): empty cells keep the system window color.
    put("Screen.BackgroundColor", get_color(SystemColorKeys::WINDOW));

    // The drop shadows are measured in pixels here. The text theme's two
    // cells sideways and one cell down would be a 32x32 pixel block on the
    // graphic font's 16x32 cell -- half a cell in each direction reads as the
    // same shadow without weighing the popup down.
    auto popup_shadow = make_resource<Shadow>(BLACK_COLOR, 0.5, Point { 8, 6 });
    put("PopupMenu.Shadow", popup_shadow);
    put("ComboBox.Popup.Shadow", popup_shadow);
    put("Dialog.Shadow", popup_shadow);
    put("ToolTip.Shadow", popup_shadow);
    put("PopupWindow.Shadow", popup_shadow);

    // The chrome is drawn in pixels here, so the button keeps its full box
    // bezel and the dialog gets a pixel double line: the lines cost the label
    // no row of its own the way the text theme's cell-sized outline would
    // (see ButtonBorder::Shape).
    auto button_border = BorderFactory { [this] {
      return make_shared_resource<laf::ButtonBorder>( //
          get_color(SystemColorKeys::CONTROL_SHADOW), //
          get_color(SystemColorKeys::CONTROL_DK_SHADOW), //
          get_color(SystemColorKeys::CONTROL_HIGHLIGHT), //
          get_color(SystemColorKeys::CONTROL_LT_HIGHLIGHT), //
          laf::ButtonBorder::Shape::BOX);
    } };
    put("Button.Border", button_border);
    put("ToggleButton.Border", button_border);

    // The text theme's focused-button face belongs to the character-cell
    // outline; the pixel button keeps its box bezel and the keyboard underline.
    put("Button.FocusBackgroundColor", std::optional<Color> { });
    put("Button.FocusForegroundColor", std::optional<Color> { });
    put("ToggleButton.FocusBackgroundColor", std::optional<Color> { });
    put("ToggleButton.FocusForegroundColor", std::optional<Color> { });

    auto dialog_border = BorderFactory { [this] {
      return make_shared_resource<LineBorder>(Stroke::DOUBLE, ACCENT_LINE, ACCENT_FACE);
    } };
    put("Dialog.Border", dialog_border);
  }

  virtual void finalize() override {
    auto levels = get<int>("TextAntialiasing", 16);
    auto stem_darkening = get<int>("TextStemDarkening", 0);
    this->glyph_font = this->glyph_font_provider
        ? this->glyph_font_provider(levels, stem_darkening)
        : std::make_shared<SixelFont>(levels, stem_darkening);
    this->text_metrics = std::make_shared<SixelTextMetrics>(get<Font>("Font", Font { }), this->glyph_font);
  }
};

}
