#include <tui++/lookandfeel/IconButtonUI.h>

#include <tui++/Graphics.h>
#include <tui++/IconButton.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

namespace tui::laf {

std::optional<Dimension> IconButtonUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto const &button = static_cast<IconButton const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width('M');
  return Dimension { (button.face_width + button.trailing_gap) * cell, metrics->get_line_height() };
}

void IconButtonUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &button = static_cast<IconButton const &>(*c);
  auto foreground = button.get_foreground_color();
  auto background = button.get_background_color();
  if (button.pressed or button.is_focus_owner()) {
    // The face is the glyph's cell run; the trailing gap keeps the parent's
    // cells, so a focused rightmost icon still leaves its edge padding.
    g.set_background_color(foreground.value_or(WHITE_COLOR));
    g.set_foreground_color(background.value_or(BLACK_COLOR));
    auto cell = screen.get_text_metrics()->get_char_width('M');
    g.fill_rect(0, 0, button.face_width * cell, button.get_height());
  } else if (foreground) {
    g.set_foreground_color(foreground);
  }
  g.draw_string(button.glyph, 0, 0);
}

}
