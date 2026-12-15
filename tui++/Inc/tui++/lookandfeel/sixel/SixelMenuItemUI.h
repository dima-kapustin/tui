#pragma once

#include <tui++/lookandfeel/MenuItemUI.h>
#include <tui++/lookandfeel/Translations.h>
#include <tui++/TextMetrics.h>

#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/basic/ToggleIndicator.h>
#include <tui++/MenuItem.h>
#include <tui++/Screen.h>
#include <tui++/util/utf-8.h>

namespace tui::laf {

// Fills a menu row before its label is drawn: the selection colors while armed,
// otherwise the item's (or its parent's) background. A sixel repaint reaches
// only the damaged row, so without the fill the reserved indicator column and
// the margins keep the previous highlight.
inline void fill_menu_row(Graphics &g, MenuItem const &item, Color const &selection_background, Color const &selection_foreground) {
  auto background = g.get_background_color();
  if (item.is_armed()) {
    background = selection_background;
    g.set_foreground_color(selection_foreground);
  } else if (not background) {
    background = item.get_background_color();
    if (not background) {
      if (auto parent = item.get_parent()) {
        background = parent->get_background_color();
      }
    }
  }
  if (background) {
    g.set_background_color(background);
    g.fill_rect(0, 0, item.get_width(), item.get_height());
  }
}

// Pixel-level menu item UI: sizes and text positions are expressed in pixels.
// The label is inset by the theme's "MenuItem.Margin" (pixels on the graphic
// screen) and the text is vertically centered in the remaining area. Rows of
// a popup that holds check/radio items reserve the indicator column in front
// of the label (see menu_check_column), like their text-screen counterparts.
class SixelMenuItemUI: public MenuItemUI {
public:
  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override {
    auto menu_item = std::static_pointer_cast<const MenuItem>(c);
    auto text = displayed_text(*menu_item, menu_item->get_text());
    auto metrics = screen.get_text_metrics();
    auto width = text.empty() ? 0 : metrics->get_width(text);
    auto margin = LookAndFeel::get<Insets>("MenuItem.Margin", Insets { 2, 2, 2, 2 });
    if (menu_check_column(menu_item.get())) {
      width += indicator_column_width(*metrics);
    }
    if (auto accelerator = accelerator_text(menu_item.get()); not accelerator.empty()) {
      width += LookAndFeel::get<int>("MenuItem.IconTextGap", 4) + metrics->get_width(accelerator);
    }
    return Dimension { width + margin.left + margin.right, metrics->get_line_height() };
  }

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
    auto menu_item = std::static_pointer_cast<const MenuItem>(c);
    auto margin = LookAndFeel::get<Insets>("MenuItem.Margin", Insets { 2, 2, 2, 2 });

    // The hovered/selected item is painted on the selection colors; the fill
    // spans the whole row so the highlight reads as a solid band.
    fill_menu_row(g, *menu_item, get_selection_background(menu_item.get()), get_selection_foreground(menu_item.get()));

    // The line box is twice the font size; center it vertically in the area
    // left inside the margin.
    auto glyph_height = 2 * g.get_font().get_size();
    auto y = margin.top + (menu_item->get_height() - margin.top - margin.bottom - glyph_height) / 2;

    // Check/radio items paint their indicator in the reserved column; the
    // label starts after it (see the text-screen MenuItemUI for the column
    // semantics).
    auto metrics = screen.get_text_metrics();
    auto label = displayed_text(*menu_item, menu_item->get_text());
    auto label_x = margin.left;
    auto indicator = menu_item_indicator(menu_item.get());
    if (menu_check_column(menu_item.get())) {
      label_x += indicator_column_width(*metrics);
      if (indicator != IndicatorKind::NONE) {
        paint_indicator(g, *metrics, indicator, margin.left, y, menu_item->is_selected());
      }
    }
    g.draw_string(label, label_x, y);

    auto accelerator = accelerator_text(menu_item.get());
    if (not accelerator.empty() and menu_item->get_width() > 0) {
      auto x = menu_item->get_width() - margin.right - metrics->get_width(accelerator);
      auto title_width = label.empty() ? 0 : metrics->get_width(label);
      if (x >= label_x + title_width) {
        auto previous = g.get_foreground_color();
        if (menu_item->is_enabled() and not menu_item->is_armed()) {
          if (auto color = LookAndFeel::get<std::optional<Color>>(menu_item.get(), "MenuItem.AcceleratorForegroundColor")) {
            g.set_foreground_color(*color);
          }
        }
        g.draw_string(accelerator, x, y);
        g.set_foreground_color(previous);
      }
    }

    // The mnemonic letter (the Alt+shortcut key, like "File" with mnemonic
    // 'F') is drawn bold with a single underline beneath the glyph, mirroring
    // the text screen's bold+underline mnemonic. The label was already drawn
    // above; the bold glyph is a superset of the plain one (each stroke is
    // mirrored one column to the right), so re-drawing the letter in bold
    // over it thickens it in place. The underline is a real pixel line in the
    // text color, spanning the glyph's cell at the bottom of the glyph box.
    auto mnemonic = menu_item->get_mnemonic().get_code();
    if (mnemonic != 0) {
      auto const &text = label;
      auto wanted = mnemonic >= 'A' and mnemonic <= 'Z' ? mnemonic - 'A' + 'a' : mnemonic;
      auto x = label_x;
      auto index = std::size_t { 0 };
      while (index < text.size()) {
        auto code = char32_t { };
        auto len = util::mb_to_c32(text.data() + index, text.size() - index, &code);
        if (len <= 0) {
          index += 1;
          continue;
        }
        auto folded = code >= 'A' and code <= 'Z' ? code - 'A' + 'a' : code;
        if (folded == wanted) {
          auto font = g.get_font();
          auto style = font.get_style();
          font.set_style(style | Font::BOLD);
          g.set_font(font);
          g.draw_char(Char(code), x, y);
          font.set_style(style);
          g.set_font(font);
          g.draw_hline(x, y + glyph_height - 1, metrics->get_char_width(code));
          break;
        }
        x += metrics->get_char_width(code);
        index += std::size_t(len);
      }
    }
  }
};

}
