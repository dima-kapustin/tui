#include <tui++/lookandfeel/DropDownButtonUI.h>

#include <tui++/ComboBox.h>
#include <tui++/Screen.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>

namespace tui::laf {

void DropDownButtonUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "DropDownButton.BackgroundColor", "DropDownButton.ForegroundColor");
}

void DropDownButtonUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::uninstall_ui(c);
}

void DropDownButtonUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width(Symbols::TRIANGLE_DOWN_POINTING_BLACK.get_code());
  auto line = metrics->get_line_height();
  auto x = std::max(0, c->get_width() - cell);
  auto y = std::max(0, (c->get_height() - line) / 2);

  auto background = c->get_background_color().value_or(Color { 0xC0, 0xC0, 0xC0 });
  auto foreground = c->get_foreground_color().value_or(Color { 0, 0, 0 });

  // The open dropdown reads as the arrow pressed in: its cell takes the
  // foreground and the glyph the background, as the combo painted it before
  // the button owned the arrow.
  auto combo = dynamic_cast<ComboBox const *>(c->get_parent().get());
  if (combo and combo->is_popup_visible()) {
    g.set_background_color(foreground);
    g.fill_rect(x, y, cell, line);
    g.set_foreground_color(background);
    g.draw_char(Symbols::TRIANGLE_DOWN_POINTING_BLACK, x, y);
    g.set_background_color(background);
    g.set_foreground_color(foreground);
  } else {
    g.set_foreground_color(foreground);
    g.draw_char(Symbols::TRIANGLE_DOWN_POINTING_BLACK, x, y);
  }
}

}
