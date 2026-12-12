#include <tui++/border/LineBorder.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <algorithm>

namespace tui {

Insets LineBorder::get_border_insets(const Component &c) const {
  // The text screen draws every stroke one cell thick; the graphic screen
  // draws them in pixels (LIGHT/DASHED 1, HEAVY/BOLD 2, DOUBLE 3). The
  // insets must match so the content does not overlap the border.
  if (screen.get_text_metrics()->get_line_height() == 1) {
    return {1, 1, 1, 1};
  }
  switch (this->stroke) {
  case Stroke::LIGHT:
  case Stroke::DASHED:
    return {1, 1, 1, 1};
  case Stroke::HEAVY:
  case Stroke::BOLD:
    return {2, 2, 2, 2};
  case Stroke::DOUBLE:
    return {3, 3, 3, 3};
  }
  return {1, 1, 1, 1};
}

void LineBorder::paint_border(const Component &c, Graphics &g, int x, int y, int width, int height) const {
  g.set_stroke(this->stroke);
  g.set_foreground_color(this->line_color);
  g.set_background_color(this->background_color);

  // The border's own face. The text screen fills each border cell with it
  // while drawing the box glyphs; the pixel screen only strokes the lines, so
  // the band between a double line would show the component's face. Fill the
  // ring first on both backends, so a colored border reads the same.
  if (this->background_color and width > 0 and height > 0) {
    auto insets = get_border_insets(c);
    auto top = std::min(insets.top, height);
    auto bottom = std::min(insets.bottom, height);
    auto left = std::min(insets.left, width);
    auto right = std::min(insets.right, width);
    auto middle_height = std::max(0, height - top - bottom);
    g.fill_rect(x, y, width, top);
    g.fill_rect(x, y + height - bottom, width, bottom);
    if (middle_height > 0) {
      g.fill_rect(x, y + top, left, middle_height);
      g.fill_rect(x + width - right, y + top, right, middle_height);
    }
  }

  if (this->rounded) {
    g.draw_rounded_rect(x, y, width, height);
  } else {
    g.draw_rect(x, y, width, height);
  }
}

}
