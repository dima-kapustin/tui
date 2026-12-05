#pragma once

#include <tui++/lookandfeel/text/TextLookAndFeel.h>

#include <tui++/terminal/sixel/SixelTheme.h>

#include <tui++/lookandfeel/sixel/SixelMenuItemUI.h>
#include <tui++/lookandfeel/sixel/SixelMenuUI.h>
#include <tui++/lookandfeel/sixel/SixelTreeUI.h>

namespace tui::laf {

// Look-and-feel for the "sixel" (sixel) terminal. It reuses the text
// look-and-feel's delegates except for menu items and menus, whose sizes and
// text positions are expressed in pixels. The cell size the terminal reports
// is passed to the theme, which derives the pixel metrics from it.
class SixelLookAndFeel: public TextLookAndFeel {
public:
  explicit SixelLookAndFeel(Dimension cell_size = Dimension { SIXEL_CELL_WIDTH, SIXEL_CELL_HEIGHT }) {
    this->theme = std::make_shared<SixelTheme>(cell_size);
    init_theme(this->theme);
  }

  virtual std::shared_ptr<MenuItemUI> create_menu_item_ui(MenuItem *c) override {
    return std::make_shared<SixelMenuItemUI>();
  }

  virtual std::shared_ptr<MenuUI> create_menu_ui(Menu *c) override {
    return std::make_shared<SixelMenuUI>();
  }

  virtual std::shared_ptr<TreeUI> create_tree_ui(Tree *c) override {
    return std::make_shared<SixelTreeUI>();
  }
};

}
