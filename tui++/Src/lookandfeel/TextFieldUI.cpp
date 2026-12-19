#include <tui++/lookandfeel/TextFieldUI.h>

#include <tui++/CharIterator.h>
#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>

namespace tui::laf {

void TextFieldUI::install_ui(std::shared_ptr<Component> const &c) {
  // The field paints an opaque face in the theme's text-field colors; a
  // program can override either with set_background_color /
  // set_foreground_color.
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "TextField.BackgroundColor", "TextField.ForegroundColor");
  LookAndFeel::install_border(c.get(), "TextField.Border");
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "TextField.CornerRadius", 0));
}

void TextFieldUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &field = static_cast<TextField const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto insets = c->get_insets();
  auto margin = LookAndFeel::get<Insets>(c.get(), "TextField.Margin", Insets { 0, 1, 0, 1 });

  auto background = c->get_background_color().value_or(Color { 0xFF, 0xFF, 0xFF });
  auto foreground = c->get_foreground_color().value_or(Color { 0, 0, 0 });
  auto selection_background = LookAndFeel::get<std::optional<Color>>(c.get(), "TextField.SelectionBackgroundColor", std::nullopt).value_or(Color { 0, 0, 0x80 });
  auto selection_foreground = LookAndFeel::get<std::optional<Color>>(c.get(), "TextField.SelectionForegroundColor", std::nullopt).value_or(Color { 0xFF, 0xFF, 0xFF });

  g.set_background_color(background);
  g.set_foreground_color(foreground);
  if (field.get_corner_radius() > 0) {
    g.fill_rounded_rect(0, 0, c->get_width(), c->get_height());
  } else {
    g.fill_rect(0, 0, c->get_width(), c->get_height());
  }

  auto width = field.content_width();
  if (width <= 0) {
    return;
  }

  auto left = field.content_left();
  auto right = left + width;
  auto y = insets.top + margin.top + std::max(0, (c->get_height() - insets.top - insets.bottom - margin.top - margin.bottom - metrics->get_line_height()) / 2);

  auto delta = left + field.alignment_offset() - field.view_offset();
  auto sel_start = field.get_selection_start();
  auto sel_end = field.get_selection_end();
  // An unfocused field keeps its selection internally (the host's next typed
  // letter still replaces it), but paints its text plain: only a focused text
  // component shows the selection highlight.
  auto show_selection = field.is_focused_owner();

  auto cell = delta;
  auto unit = metrics->get_char_width('M');
  for (auto offset = std::size_t { 0 }; offset < field.text.size();) {
    auto cluster = util::cluster_at(field.text, offset);
    if (cluster.length == 0) {
      break;
    }
    auto glyph_width = cluster.width * unit;
    if (cell + glyph_width > left and cell < right) {
      if (show_selection and offset >= sel_start and offset < sel_end) {
        g.set_background_color(selection_background);
        g.set_foreground_color(selection_foreground);
      } else {
        g.set_background_color(background);
        g.set_foreground_color(foreground);
      }
      g.draw_string(std::string_view(field.text).substr(offset, cluster.length), cell, y);
    }
    cell += glyph_width;
    offset += cluster.length;
  }

  // The placeholder hint, painted while the content is empty: the same
  // content geometry and clip as the text, aligned by its own width.
  auto hint = std::string_view { };
  auto hint_offset = 0;
  if (field.text.empty() and not field.placeholder.empty()) {
    hint = field.placeholder;
    hint_offset = field.alignment_offset(metrics->get_width(hint));
    auto hint_color = LookAndFeel::get<std::optional<Color>>(c.get(), "TextField.PlaceholderColor", std::nullopt).value_or(Color { 0x80, 0x80, 0x80 });
    g.set_background_color(background);
    g.set_foreground_color(hint_color);
    auto cell = left + hint_offset;
    for (auto offset = std::size_t { 0 }; offset < hint.size();) {
      auto cluster = util::cluster_at(hint, offset);
      if (cluster.length == 0) {
        break;
      }
      auto glyph_width = cluster.width * unit;
      if (cell + glyph_width > left and cell < right) {
        g.draw_string(hint.substr(offset, cluster.length), cell, y);
      }
      cell += glyph_width;
      offset += cluster.length;
    }
  }

  // The caret, drawn after the text so the selection cannot hide it: the
  // glyph at the caret (a space past the last one) with the field's colors
  // swapped -- a solid block on both backends, like the combo box's editor.
  // Over a hint it draws the hint's first glyph, so the block does not erase
  // it.
  auto caret_cell = left + (hint.empty() ? field.alignment_offset() : hint_offset) + field.cells_before(field.dot) - field.view_offset();
  if (field.is_caret_showing() and caret_cell >= left and caret_cell < right) {
    auto length = std::size_t { };
    auto caret_code = field.dot < field.text.size() ? TextField::code_at(field.text, field.dot, length) : char32_t(' ');
    if (not hint.empty() and field.dot == 0) {
      caret_code = TextField::code_at(hint, 0, length);
    }
    g.set_background_color(foreground);
    g.set_foreground_color(background);
    g.draw_char(Char(caret_code), caret_cell, y);
  }
}

}
