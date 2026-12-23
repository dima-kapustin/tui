#include <tui++/effects/TextEffectView.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <algorithm>
#include <utility>

namespace tui::effects {

namespace {

class TextEffectUI final: public laf::ComponentUI {
public:
  void install_ui(std::shared_ptr<Component> const &c) override {
    ComponentUI::install_ui(c);
    c->set_opaque(false);
  }

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
    auto const &view = static_cast<TextEffectView const &>(*c);
    auto const &grid = view.get_grid();
    auto const columns = grid.get_columns();
    auto const rows = grid.get_rows();
    if (columns <= 0 or rows <= 0 or view.get_width() <= 0 or view.get_height() <= 0) {
      return;
    }

    auto metrics = screen.get_text_metrics();
    auto const cell_width = std::max(1, metrics ? metrics->get_char_width('M') : 1);
    auto const cell_height = std::max(1, metrics ? metrics->get_line_height() : 1);
    if (metrics) {
      // The pixel backend sizes a glyph by the graphics' font; the metrics'
      // font is the one its cell widths were measured with.
      g.set_font(metrics->get_font());
    }
    auto const clip = g.get_clip_rect();
    auto const first_column = std::max(0, clip.x / cell_width);
    auto const last_column = std::min(columns, (clip.x + clip.width + cell_width - 1) / cell_width);
    auto const first_row = std::max(0, clip.y / cell_height);
    auto const last_row = std::min(rows, (clip.y + clip.height + cell_height - 1) / cell_height);
    for (auto row = first_row; row < last_row; ++row) {
      for (auto column = first_column; column < last_column;) {
        auto const &cell = grid.at(column, row);
        if (cell.is_empty()) {
          ++column;
          continue;
        }
        auto const x = column * cell_width;
        auto const y = row * cell_height;
        g.set_foreground_color(cell.foreground);
        g.set_background_color(cell.background);
        g.draw_char(cell.glyph, x, y, cell.attributes);
        // A wide glyph's continuation cell must carry its colors and
        // attributes, or the terminal turns the glyph into a blank.
        if (cell.glyph.glyph_width() == 2 and column + 1 < columns) {
          g.draw_char(Char { ' ' }, x + cell_width, y, cell.attributes);
          column += 2;
        } else {
          ++column;
        }
      }
    }
  }
};

}

TextEffectView::TextEffectView() {
  set_name("text effect view");
}

void TextEffectView::set_grid(CellGrid grid) {
  this->grid = std::move(grid);
  update_preferred_size();
  invalidate();
  repaint();
}

void TextEffectView::update_ui() {
  base::update_ui();
  update_preferred_size();
  invalidate();
}

void TextEffectView::update_preferred_size() {
  auto metrics = screen.get_text_metrics();
  auto const cell_width = std::max(1, metrics ? metrics->get_char_width('M') : 1);
  auto const cell_height = std::max(1, metrics ? metrics->get_line_height() : 1);
  set_preferred_size(Dimension { this->grid.get_columns() * cell_width, this->grid.get_rows() * cell_height });
}

std::shared_ptr<laf::ComponentUI> TextEffectView::create_ui() {
  return std::make_shared<TextEffectUI>();
}

}
