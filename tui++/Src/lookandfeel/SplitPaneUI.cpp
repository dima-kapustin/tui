#include <tui++/lookandfeel/SplitPaneUI.h>

#include <tui++/Border.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/SplitPane.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>

#include <tui++/border/LineBorder.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

namespace {

void draw_arrow(Graphics &g, Rectangle const &bounds, Char const &glyph) {
  auto metrics = screen.get_text_metrics();
  auto width = metrics->get_char_width(glyph.get_code());
  auto height = metrics->get_line_height();
  g.draw_char(glyph, bounds.x + (bounds.width - width) / 2, bounds.y + (bounds.height - height) / 2);
}

}

void SplitPaneUI::install_ui(std::shared_ptr<Component> const &c) {
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "SplitPane.BackgroundColor", "SplitPane.ForegroundColor");
}

void SplitPaneUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &pane = static_cast<SplitPane const &>(*c);
  auto background = pane.get_background_color().value_or(Color { 0, 0, 0 });
  auto foreground = pane.get_foreground_color().value_or(Color { WHITE_COLOR });
  g.set_background_color(background);
  g.set_foreground_color(foreground);
  g.fill_rect(0, 0, c->get_width(), c->get_height());

  auto divider = pane.get_divider_bounds();
  auto border = LookAndFeel::get_border(&pane, "SplitPane.Divider");
  auto const *line = dynamic_cast<LineBorder const *>(border.get());
  if (not divider.empty() and line) {
    g.set_background_color(background);
    g.set_foreground_color(line->get_line_color());
    g.set_stroke(line->get_stroke());
    if (pane.get_orientation() == Orientation::HORIZONTAL) {
      g.draw_vline(divider.x + divider.width / 2, divider.y, divider.height);
    } else {
      g.draw_hline(divider.x, divider.y + divider.height / 2, divider.width);
    }
  }

  auto touch = pane.get_one_touch();
  if (not touch) {
    return;
  }
  g.set_background_color(background);
  g.set_foreground_color(pane.get_foreground_color());
  if (pane.get_orientation() == Orientation::HORIZONTAL) {
    // A collapsed side keeps only its restore arrow; otherwise the leading
    // arrow collapses the left component and the trailing one the right.
    if (touch->leading_collapsed) {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK);
    } else if (touch->trailing_collapsed) {
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_LEFT_POINTING_SMALL_BLACK);
    } else {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_LEFT_POINTING_SMALL_BLACK);
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK);
    }
  } else {
    if (touch->leading_collapsed) {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK);
    } else if (touch->trailing_collapsed) {
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_UP_POINTING_SMALL_BLACK);
    } else {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_UP_POINTING_SMALL_BLACK);
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK);
    }
  }
}

}
