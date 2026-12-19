#include <tui++/lookandfeel/ComboBoxUI.h>

#include <tui++/CharIterator.h>
#include <tui++/ComboBox.h>
#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>

namespace tui::laf {

void ComboBoxUI::install_ui(std::shared_ptr<Component> const &c) {
  this->combo = static_cast<ComboBox*>(c.get());
  // The combo's own face; the editor and the drop-down button install their
  // own "<prefix>.BackgroundColor"/"<prefix>.ForegroundColor" values.
  LookAndFeel::install_colors(c.get(), "ComboBox.BackgroundColor", "ComboBox.ForegroundColor");
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "ComboBox.CornerRadius", 0));
}

void ComboBoxUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  this->combo = nullptr;
  ComponentUI::uninstall_ui(c);
}

void ComboBoxUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &combo = static_cast<ComboBox const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto margin = LookAndFeel::get<Insets>(c.get(), "ComboBox.Margin", Insets { 0, 1, 0, 1 });
  auto insets = c->get_insets();

  auto background = c->get_background_color().value_or(Color { 0xC0, 0xC0, 0xC0 });
  auto foreground = c->get_foreground_color().value_or(Color { 0, 0, 0 });
  g.set_background_color(background);
  g.set_foreground_color(foreground);
  if (combo.get_corner_radius() > 0) {
    g.fill_rounded_rect(0, 0, c->get_width(), c->get_height());
  } else {
    g.fill_rect(0, 0, c->get_width(), c->get_height());
  }

  auto x0 = insets.left + margin.left;
  auto y0 = insets.top + margin.top;
  auto x1 = c->get_width() - insets.right - margin.right;
  auto y1 = c->get_height() - insets.bottom - margin.bottom;
  if (x1 <= x0 or y1 <= y0) {
    return;
  }

  // The editor child paints the field's text, its selection and its caret; the
  // combo paints the item text only while it has no editor. The arrow area on
  // the right is the drop-down button's, painted over this text after it.
  if (combo.is_editable()) {
    return;
  }

  auto y = y0 + std::max(0, (y1 - y0 - metrics->get_line_height()) / 2);
  auto text = combo.get_field_text();
  auto x = x0;
  for (auto it = to_chars(text), last = tui::end(it); it != last; ++it) {
    auto glyph = *it;
    auto width = metrics->get_char_width(glyph.get_code());
    if (x + width > x1) {
      break;
    }
    g.draw_char(glyph, x, y);
    x += width;
  }
}

}
