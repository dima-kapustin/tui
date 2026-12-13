#include <tui++/border/TitledBorder.h>

#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <algorithm>

namespace tui {

TitledBorder::TitledBorder(std::shared_ptr<LineBorder> line,
                           std::optional<Color> focused_color,
                           std::string title,
                           std::optional<Color> title_color,
                           std::optional<Color> focused_title_color,
                           std::optional<Color> title_background_color,
                           std::optional<Color> title_focused_background_color,
                           HorizontalAlignment title_alignment) :
    line(std::move(line)),
    focused_color(focused_color),
    title(std::move(title)),
    title_color(title_color),
    focused_title_color(focused_title_color),
    title_background_color(title_background_color),
    title_focused_background_color(title_focused_background_color),
    title_alignment(title_alignment) {
}

Insets TitledBorder::get_border_insets(Component const &c) const {
  auto insets = this->line->get_border_insets(c);
  if (not this->title.empty()) {
    if (auto metrics = screen.get_text_metrics()) {
      insets.top = std::max(insets.top, metrics->get_line_height());
    }
  }
  return insets;
}

void TitledBorder::paint_border(Component const &c, Graphics &g, int x, int y, int width, int height) const {
  auto focused = c.contains_focus();
  auto line_color = focused and this->focused_color ? this->focused_color : this->line->get_line_color();
  auto line_background = this->line->get_background_color();
  if (line_background == this->line->get_line_color()) {
    // The theme tied the border's face to its line, so the focus color moves
    // both; a theme that gives the face its own color keeps it.
    line_background = line_color;
  }

  auto painted_line = LineBorder {
      this->line->get_stroke(),
      line_color,
      line_background,
      this->line->is_rounded() };
  painted_line.paint_border(c, g, x, y, width, height);

  if (this->title.empty()) {
    return;
  }
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto insets = get_border_insets(c);
  auto available = width - insets.left - insets.right - 2;
  if (available <= 0) {
    return;
  }
  auto text = metrics->elide(this->title, available);
  if (text.empty()) {
    return;
  }

  // The title plate may use the padding cell on either side, never the line.
  auto title_x = x + insets.left + 1;
  auto title_width = metrics->get_width(text);
  switch (this->title_alignment) {
  case HorizontalAlignment::CENTER:
    title_x += (available - title_width) / 2;
    break;
  case HorizontalAlignment::RIGHT:
  case HorizontalAlignment::TRAILING:
    title_x += available - title_width;
    break;
  case HorizontalAlignment::LEFT:
  case HorizontalAlignment::LEADING:
    break;
  }
  auto background = focused ? this->title_focused_background_color : this->title_background_color;
  if (not background) {
    background = c.get_background_color();
  }
  auto foreground = focused ? this->focused_title_color : this->title_color;
  if (not foreground) {
    foreground = line_color;
  }

  auto old_foreground = g.get_foreground_color();
  auto old_background = g.get_background_color();
  auto old_stroke = g.get_stroke();
  if (background) {
    // The plate is what breaks the top line under the title; the glyph fill
    // alone would leave the padding's line showing.
    g.set_background_color(background);
    g.fill_rect(title_x - 1, y, title_width + 2, std::min(insets.top, metrics->get_line_height()));
  }
  g.set_foreground_color(foreground);
  g.set_background_color(background);
  g.draw_string(text, title_x, y);
  g.set_stroke(old_stroke);
  g.set_background_color(old_background);
  g.set_foreground_color(old_foreground);
}

}
