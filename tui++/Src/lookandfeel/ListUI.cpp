#include <tui++/lookandfeel/ListUI.h>

#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/list/ListCellRenderer.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>

namespace tui::laf {

void ListUI::install_ui(std::shared_ptr<Component> const &c) {
  // The list paints an opaque face in the theme's list colors; a program can
  // override either with set_background_color / set_foreground_color.
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "List.BackgroundColor", "List.ForegroundColor");
}

void ListUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &list = static_cast<List const &>(*c);
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto row_height = std::max(1, metrics->get_line_height());
  auto margin = LookAndFeel::get<Insets>(c.get(), "List.Margin", Insets { 0, 1, 0, 1 });
  auto background = c->get_background_color().value_or(Color { 0xC0, 0xC0, 0xC0 });
  auto foreground = c->get_foreground_color().value_or(Color { 0, 0, 0 });
  auto selection_background = LookAndFeel::get<Color>(c.get(), "List.SelectionBackgroundColor", Color { 0, 0, 0x80 });
  auto selection_foreground = LookAndFeel::get<Color>(c.get(), "List.SelectionForegroundColor", Color { 0xFF, 0xFF, 0xFF });

  g.set_background_color(background);
  g.fill_rect(0, 0, c->get_width(), c->get_height());

  auto count = list.get_item_count();
  if (count == 0) {
    return;
  }

  // Only the rows inside the viewport are visible (the view is sized to the
  // whole content); painting them is all a frame needs.
  auto top = size_t { 0 };
  auto visible = size_t(std::max(0, c->get_height()) / row_height);
  if (auto viewport = list.get_viewport()) {
    top = size_t(std::max(0, viewport->get_view_position().y) / row_height);
    visible = size_t((std::max(0, viewport->get_height()) + row_height - 1) / row_height);
  }
  auto bottom = std::min(count, top + visible);

  auto renderer = list.get_cell_renderer();
  auto selection = list.get_selection_model();
  auto width = c->get_width();
  auto text_width = std::max(0, width - margin.left - margin.right);
  for (auto index = top; index != bottom; ++index) {
    auto text = list.get_model()->get_item_at(index);
    auto row_bounds = Rectangle { 0, int(index) * row_height, width, row_height };
    auto selected = selection->is_selected_index(index);
    if (selected) {
      g.set_background_color(selection_background);
      g.fill_rect(row_bounds);
    }

    // The row's own graphics keeps a renderer from painting over a neighbour
    // and puts the row origin at (0, 0).
    auto row_graphics = g.create(row_bounds);
    row_graphics->set_background_color(selected ? selection_background : background);
    row_graphics->set_foreground_color(selected ? selection_foreground : foreground);
    renderer->paint_cell(*row_graphics, ListCellContext { list, { 0, 0, width, row_height }, margin.left, text_width, index, text, selected, c->is_focus_owner() });
  }
}

}
