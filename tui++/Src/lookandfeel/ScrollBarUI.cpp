#include <tui++/lookandfeel/ScrollBarUI.h>

#include <tui++/Graphics.h>
#include <tui++/ScrollBar.h>
#include <tui++/Screen.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

void ScrollBarUI::install_ui(std::shared_ptr<Component> const &c) {
  this->scroll_bar = static_cast<ScrollBar*>(c.get());
  LookAndFeel::install_colors(c.get(), "ScrollBar.BackgroundColor", "ScrollBar.ForegroundColor");
}

void ScrollBarUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  this->scroll_bar = nullptr;
  ComponentUI::uninstall_ui(c);
}

void ScrollBarUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &bar = static_cast<ScrollBar const &>(*c);
  auto w = bar.get_width();
  auto h = bar.get_height();

  if (auto bg = c->get_background_color()) {
    g.set_background_color(bg);
    g.fill_rect(0, 0, w, h);
  }

  auto fg = c->get_foreground_color();
  g.set_foreground_color(fg);

  // Arrow cells. A terminal has no "up"/"down" arrows in ASCII; the caret
  // (^) and the letter (v) it fell back to before have very different visual
  // heights, so use the dedicated arrow glyphs (one cell each) for all four.
  auto cell_w = bar.cell_width();
  auto cell_h = bar.cell_height();
  if (bar.get_orientation() == Orientation::VERTICAL) {
    if (h >= cell_h) {
      g.draw_char(Symbols::ARROW_UP, 0, 0);
    }
    if (h >= 2 * cell_h) {
      g.draw_char(Symbols::ARROW_DOWN, 0, h - cell_h);
    }
  } else {
    if (w >= cell_w) {
      g.draw_char(Symbols::ARROW_LEFT, 0, 0);
    }
    if (w >= 2 * cell_w) {
      g.draw_char(Symbols::ARROW_RIGHT, w - cell_w, 0);
    }
  }

  // The thumb is a solid block in the foreground color. Filling with the
  // foreground as the background paints the same block on both screens --
  // cells on the text screen, pixels on the graphic screen -- and replaces
  // the INVERSE space cells the text-only version needed (the sixel graphics
  // ignores attributes).
  auto thumb = bar.get_thumb_rect();
  if (fg and not thumb.empty()) {
    g.set_background_color(fg);
    g.fill_rect(thumb);
  }

  // Remember where the thumb was painted: the model listener damages this
  // rect plus the new thumb rect, so a resize (whose full repaint skips the
  // listener) still leaves an accurate previous thumb for the next change.
  bar.last_thumb_rect = thumb;
}

}
