#pragma once

#include <tui++/terminal/text/TextTheme.h>

#include <tui++/border/BevelBorder.h>
#include <tui++/border/CompoundBorder.h>
#include <tui++/border/LineBorder.h>

#include <tui++/Dimension.h>
#include <tui++/Font.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/SystemColorKeys.h>
#include <tui++/lookandfeel/basic/ButtonBorder.h>

#include <tui++/Insets.h>
#include <tui++/Shadow.h>

namespace tui {

// Theme installed alongside the "sixel" (sixel) terminal. It shares the
// text theme's color and border defaults; the pixel-level differences in
// component sizing and layout live in SixelLookAndFeel and its UI delegates.
// The cell size is part of the theme's input: the font, the menu insets and
// the other cell-derived pixel metrics scale with it.
class SixelTheme: public TextTheme {
  Dimension cell_size;

public:
  explicit SixelTheme(Dimension cell_size = Dimension { SIXEL_CELL_WIDTH, SIXEL_CELL_HEIGHT }) :
      cell_size(cell_size) {
  }

protected:
  virtual void init() override {
    TextTheme::init();

    // The default font fills one cell; its size is the cell width in pixels.
    put("DefaultFont", Font { "Monospaced", this->cell_size.width, Font::PLAIN });

    // Menu labels keep the text layout's one-cell gap instead of the text
    // theme's cell count: at the sixel cell size a flat pixel margin leaves
    // neighbouring menu-bar labels almost touching.
    auto const menu_margin = make_resource<Insets>(2, this->cell_size.width, 2, this->cell_size.width);
    put("MenuItem.margin", menu_margin);
    put("Menu.margin", menu_margin);
    put("ComboBox.margin", make_resource<Insets>(2, 2, 2, 2));
    put("PopupMenuSeparator.margin", make_resource<Insets>(2, 2, 2, 2));

    // Antialiasing shades per glyph: every shade is a blend color the sixel
    // encoder must put in a band's palette. 0 draws hard-edged text.
    put("TextAntialiasing", 8);

    // The outline face's stems are ~1-2 px at the 16 px advance and lose
    // weight to antialiasing; darkening the partial coverage gives the text
    // the weight the terminal's hinted cell font has (0..100 percent).
    put("TextStemDarkening", 50);

    // The color of a pixel no window paints, when the terminal does not report
    // its own background (OSC 11): empty cells keep the system window color.
    put("Screen.BackgroundColor", get_color(SystemColorKeys::WINDOW));

    // The drop shadows are measured in pixels here. The text theme's two
    // cells sideways and one cell down would be a 32x32 pixel block on the
    // graphic font's 16x32 cell -- half a cell in each direction reads as the
    // same shadow without weighing the popup down.
    auto popup_shadow = make_resource<Shadow>(BLACK_COLOR, 0.5, Point { 8, 6 });
    put("PopupMenu.Shadow", popup_shadow);
    put("ComboBox.Shadow", popup_shadow);
    put("Dialog.Shadow", popup_shadow);

    // The chrome is drawn in pixels here, so the button keeps its full box
    // bezel and the dialog its raised internal-frame box: the lines are one
    // pixel thick and cost the label no row of its own the way the text
    // theme's cell-sized outline would (see ButtonBorder::Shape).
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
      static auto border = make_shared_resource<CompoundBorder>( //
          std::make_shared<BevelBorder>( //
              BevelBorder::RAISED, //
              get_color("InternalFrame.BorderLight"), //
              get_color("InternalFrame.BorderHighlight"), //
              get_color("InternalFrame.BorderDarkShadow"), //
              get_color("InternalFrame.BorderShadow")), //
          std::make_shared<LineBorder>( //
              Stroke::LIGHT, //
              get_color("InternalFrame.BorderColor")));
      return border;
    } };
    put("Dialog.Border", dialog_border);
  }
};

}
