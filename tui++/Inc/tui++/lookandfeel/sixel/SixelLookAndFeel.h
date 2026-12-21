#pragma once

#include <tui++/lookandfeel/text/TextLookAndFeel.h>

#include <tui++/terminal/sixel/SixelCell.h>
#include <tui++/terminal/sixel/SixelTheme.h>

#include <tui++/lookandfeel/sixel/SixelMenuItemUI.h>
#include <tui++/lookandfeel/sixel/SixelMenuUI.h>
#include <tui++/lookandfeel/sixel/SixelSignalWaveUI.h>
#include <tui++/graph/SixelGraphViewUI.h>
#include <tui++/lookandfeel/sixel/SixelTreeTableUI.h>
#include <tui++/lookandfeel/sixel/SixelTreeUI.h>

#include <map>
#include <memory>
#include <utility>

namespace tui::laf {

// Look-and-feel for the "sixel" (sixel) terminal. It reuses the text
// look-and-feel's delegates except for menu items and menus (pixel sizes and
// text positions) and the tree and tree-table guides (pixel lines instead of
// glyphs). The cell size the terminal reports is passed to the theme, which
// derives the pixel metrics from it.
class SixelLookAndFeel: public TextLookAndFeel {
  Dimension cell_size;
  // How one framebuffer pixel is displayed on screen (see SixelScreen): the
  // raster font compresses glyph ink by it to keep the face's proportions.
  double unit_aspect;
  // The rasterizer is shared by every theme with the same antialiasing and
  // stem darkening, so a preview theme does not cold-start the glyph cache.
  mutable std::map<std::pair<int, int>, std::shared_ptr<SixelFont>> glyph_fonts;

public:
  explicit SixelLookAndFeel(Dimension cell_size = Dimension { SIXEL_CELL_WIDTH, SIXEL_CELL_HEIGHT }, double unit_aspect = 1.0) :
      cell_size(cell_size),
      unit_aspect(unit_aspect) {
    init_theme(this->create_theme());
  }

protected:
  virtual std::shared_ptr<Theme> create_theme() const override {
    return std::make_shared<SixelTheme>(this->cell_size, [this](int levels, int stem_darkening) {
      return this->get_glyph_font(levels, stem_darkening);
    });
  }

private:
  std::shared_ptr<SixelFont> get_glyph_font(int levels, int stem_darkening) const {
    auto key = std::pair { levels, stem_darkening };
    if (auto found = this->glyph_fonts.find(key); found != this->glyph_fonts.end()) {
      return found->second;
    }
    auto font = std::make_shared<SixelFont>(levels, stem_darkening, this->unit_aspect);
    this->glyph_fonts.emplace(key, font);
    return font;
  }

public:

  virtual std::shared_ptr<MenuItemUI> create_menu_item_ui(MenuItem *c) override {
    return std::make_shared<SixelMenuItemUI>();
  }

  virtual std::shared_ptr<MenuUI> create_menu_ui(Menu *c) override {
    return std::make_shared<SixelMenuUI>();
  }

  virtual std::shared_ptr<SignalWaveUI> create_signal_wave_ui(SignalWave *c) override {
    return std::make_shared<SixelSignalWaveUI>();
  }

  virtual std::shared_ptr<GraphViewUI> create_graph_view_ui(GraphView *c) override {
    return std::make_shared<SixelGraphViewUI>();
  }

  virtual std::shared_ptr<TreeUI> create_tree_ui(Tree *c) override {
    return std::make_shared<SixelTreeUI>();
  }

  virtual std::shared_ptr<TreeTableUI> create_tree_table_ui(TreeTable *c) override {
    return std::make_shared<SixelTreeTableUI>();
  }
};

}
