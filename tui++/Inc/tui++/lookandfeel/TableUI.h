#pragma once

#include <tui++/Border.h>
#include <tui++/Color.h>
#include <tui++/Graphics.h>
#include <tui++/Symbols.h>
#include <tui++/Table.h>
#include <tui++/border/LineBorder.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/table/TableCellRenderer.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace tui::laf {

// The look and feel of a Table: painting on either backend (the pinned
// column header, visible rows and cells, selection band and separators) and
// the interactions -- window key forwarder, mouse press/click, header focus,
// column-resize drag, and the cell-editing Escape and focus-loss policy. The
// table keeps its models, selection, header state and layout; TreeTable
// subclasses this delegate for its tree gestures and cell painting.
// An optional Table.AlternateRowBackgroundColor stripes odd display rows; the
// selection and focus faces still take precedence.
class TableUI: public ComponentUI {
  class KeyForwarder;
  class ColumnResizeObserver;

  MousePressedListener mouse_pressed_listener;
  MouseClickedListener mouse_clicked_listener;
  std::function<void(FocusEvent &)> focus_listener;
  std::function<void(FocusEvent &)> editing_focus_listener;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  std::optional<size_t> resizing_column;
  int resize_start_x = 0;
  int resize_applied_cells = 0;
  bool suppress_header_click = false;
  std::shared_ptr<ColumnResizeObserver> resize_observer;
  std::weak_ptr<Component> editing_component;

public:
  virtual ~TableUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the table becomes displayable, or
  // when the look-and-feel is installed while the table already has a window.
  void attach_to_window();
  void detach_from_window();

  // Called by the table when the active cell-editing session may have
  // started, stopped or moved to another editor component.
  void editing_changed();

protected:
  Table *table = nullptr;

  virtual void key_pressed(KeyEvent &e);
  virtual void mouse_pressed(MousePressEvent &e);
  virtual void mouse_clicked(MouseClickEvent &e);
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
    auto const &table = static_cast<Table const &>(*c);
    auto rows = int(table.get_row_count());
    auto columns = table.get_column_count();
    auto header_height = table.get_header_height();
    auto header_top = table.get_header_top();
    auto clip = g.get_clip_rect();

    auto table_background = table.get_background_color().value_or(Color { 0, 0, 0 });
    auto table_foreground = table.get_foreground_color().value_or(Color { WHITE_COLOR });
    // An optional alternate row face; a row takes it on odd display indices.
    // The theme supplies it (or a program through the same client property),
    // so the parity belongs to the look, not to the table's data.
    auto alternate_row_background = LookAndFeel::get<std::optional<Color>>(&table, "Table.AlternateRowBackgroundColor");
    auto row_background = [&](size_t row) {
      return alternate_row_background and row % 2 == 1 ? *alternate_row_background : table_background;
    };
    auto selection_background = LookAndFeel::get<Color>(&table, "Table.SelectionBackgroundColor", Color { 0, 0, 128 });
    auto selection_foreground = LookAndFeel::get<Color>(&table, "Table.SelectionForegroundColor", Color { WHITE_COLOR });
    // The focused cell inside a selected row takes a brighter shade of the
    // selection (unless the theme or program overrides the keys), so the row
    // keeps one band while the lead cell stands out. A selection already at
    // white has no brighter shade, so it falls back to the darker one.
    auto default_focus_background = selection_background.brighter();
    if (default_focus_background == selection_background) {
      default_focus_background = selection_background.darker();
    }
    auto focus_cell_background = LookAndFeel::get<Color>(&table, "Table.FocusCellBackgroundColor", default_focus_background);
    auto focus_cell_foreground = LookAndFeel::get<Color>(&table, "Table.FocusCellForegroundColor", selection_foreground);
    // The two grid directions are lines of their own: a grid line is a Border
    // whose stroke and color come from the theme, and a direction the theme
    // leaves undefined is simply not painted.
    auto vertical_border = table.is_vertical_lines_shown() ? LookAndFeel::get_border(&table, "Table.Grid.Vertical") : std::shared_ptr<Border> { };
    auto vertical_rule = dynamic_cast<LineBorder const *>(vertical_border.get());
    auto horizontal_border = LookAndFeel::get_border(&table, "Table.Grid.Horizontal");
    auto horizontal_rule = dynamic_cast<LineBorder const *>(horizontal_border.get());
    auto horizontal_height = table.get_horizontal_line_height();
    auto show_vertical_lines = table.is_vertical_lines_shown();

    auto selected = table.get_selection_model()->get_selected_cell();
    auto edited = table.get_edited_cell();
    auto row_selection = table.is_row_selection_enabled();
    auto cell_focus = table.has_cell_focus();

    // One body cell's face and content. The row loop uses it for 1x1 cells;
    // the block pass uses it for a merged cell and asks it to fill the face,
    // which also covers the grid and the covered rows' bands under the block.
    auto paint_body_cell = [&](size_t row, size_t column, Rectangle const &cell_bounds, bool row_selected, bool fill_background) {
      auto cell_edited = edited and edited->row == row and edited->column == column;
      auto selection_band = row_selected and row_selection;
      auto focus_cell = selection_band and cell_focus and selected->column == column and not cell_edited;
      auto cell_selected = row_selected and not row_selection and selected->column == column and not cell_edited;
      auto selected_cell = selection_band or cell_selected;
      auto background = focus_cell ? focus_cell_background : (cell_selected or selection_band ? selection_background : row_background(row));
      auto foreground = focus_cell ? focus_cell_foreground : (cell_selected or selection_band ? selection_foreground : table_foreground);
      if (fill_background or cell_selected or focus_cell) {
        g.set_background_color(background);
        g.fill_rect(cell_bounds);
      }

      // The editor leaves the edited cell's last character cell to the table
      // as the column delimiter, so the renderer is clipped before it.
      auto paint_bounds = cell_edited
          ? Rectangle { cell_bounds.x, cell_bounds.y, std::max(1, cell_bounds.width - table.get_cell_width()), cell_bounds.height }
          : cell_bounds;

      // The cell's own graphics keeps a renderer from painting over its
      // neighbour, and puts the cell origin at (0, 0).
      auto cell_graphics = g.create(paint_bounds);
      cell_graphics->set_background_color(background);
      cell_graphics->set_foreground_color(foreground);
      // The renderer still lays out against the whole cell; the clip keeps it
      // out of the delimiter cell the editor leaves to the table.
      paint_cell(*cell_graphics, table, row, column, cell_bounds, selected_cell);

      if (cell_edited) {
        // The editor leaves the edited cell's last character cell uncovered; paint it
        // as the row's background so a delimiter (or the table's trailing edge)
        // never shows the selection face or the renderer's content.
        auto strip = table.get_cell_width();
        g.set_background_color(row_background(row));
        g.fill_rect(cell_bounds.x + cell_bounds.width - strip, cell_bounds.y, strip, cell_bounds.height);
      }

      // A merged block covers the grid inside it; restore its edge separators
      // on its own face. The left separator cell belongs to the column before
      // the block but sits on the block's edge. An edited block leaves both
      // to the plain grid, as a 1x1 edited cell does.
      if (fill_background and show_vertical_lines and vertical_rule) {
        auto span = table.get_cell_span(row, column);
        auto delimiter_background = cell_edited ? row_background(row) : background;
        g.set_stroke(vertical_rule->get_stroke());
        g.set_foreground_color(vertical_rule->get_line_color());
        if (span.column + span.columns < columns) {
          auto x = cell_bounds.x + cell_bounds.width - 1;
          g.set_background_color(delimiter_background);
          g.fill_rect(x, cell_bounds.y, 1, cell_bounds.height);
          g.draw_vline(x, cell_bounds.y, cell_bounds.height);
        }
        if (span.column > 0) {
          auto x = cell_bounds.x - 1;
          g.set_background_color(delimiter_background);
          g.fill_rect(x, cell_bounds.y, 1, cell_bounds.height);
          g.draw_vline(x, cell_bounds.y, cell_bounds.height);
        }
      }
    };

    // Rows have their own heights, so the first visible one is the row band
    // containing the clip top and the last is the first band starting at or
    // below the clip bottom. A clip in the header starts at row 0.
    auto first_row = std::max(0, table.get_row_at(clip.y));
    auto last_row = first_row;
    while (last_row < rows and table.get_row_bounds(size_t(last_row)).y < clip.y + clip.height) {
      ++last_row;
    }
    for (auto row = first_row; row < last_row; ++row) {
      auto row_bounds = table.get_row_bounds(size_t(row));
      auto row_selected = selected and selected->row == size_t(row);
      auto selection_band = row_selected and row_selection;
      auto row_color = row_background(size_t(row));

      // Every row sets its background, not only a selected one: the text
      // backend stores the background with each glyph, so a row painted after
      // the selection band would otherwise keep the band's color. When the
      // alternate face is on, every row fills its own band too, so the stripe
      // also covers the cells the renderer leaves empty.
      g.set_background_color(selection_band ? selection_background : row_color);
      g.set_foreground_color(selection_band ? selection_foreground : table_foreground);
      if (selection_band or alternate_row_background) {
        g.fill_rect(row_bounds);
      }

      for (auto column = size_t { 0 }; column < columns; ++column) {
        auto cell_bounds = table.get_cell_bounds(size_t(row), column);
        if (cell_bounds.empty() or not g.hit_clip_rect(cell_bounds)) {
          continue;
        }
        // A merged block is painted after the grid so it covers the lines
        // inside it; a covered cell has no bounds and is skipped above.
        if (table.get_cell_span(size_t(row), column).is_multi_cell()) {
          continue;
        }
        paint_body_cell(size_t(row), column, cell_bounds, row_selected, false);
      }
    }

    if (show_vertical_lines and vertical_rule and columns > 1 and first_row < last_row) {
      // Each separator cell belongs to the cell on its left, so it carries
      // that cell's background. A selected cell owns its right separator and
      // the previous column's, its left edge; the focused cell of a selected
      // row owns both, so its band reads as one. An edited cell leaves both to
      // the plain grid, and drawing the line one row at a time keeps the band
      // continuous.
      g.set_stroke(vertical_rule->get_stroke());
      g.set_foreground_color(vertical_rule->get_line_color());
      for (auto row = first_row; row < last_row; ++row) {
        auto row_bounds = table.get_row_bounds(size_t(row));
        auto row_color = row_background(size_t(row));
        auto focus_row = selected and row_selection and cell_focus and selected->row == size_t(row);
        for (auto column = size_t { 0 }; column + 1 < columns; ++column) {
          auto x = table.get_column_x(column) + table.get_column_width(column) - 1;
          if (not g.hit_clip_rect(x, row_bounds.y, 1, row_bounds.height)) {
            continue;
          }
          auto delimiter_edited = edited and edited->row == size_t(row) and
              (edited->column == column or edited->column == column + 1);
          auto delimiter_focus = focus_row and not delimiter_edited and
              (selected->column == column or selected->column == column + 1);
          auto delimiter_selected = not delimiter_edited and not delimiter_focus and selected and selected->row == size_t(row) and
              (row_selection or selected->column == column or selected->column == column + 1);
          if (delimiter_focus) {
            g.set_background_color(focus_cell_background);
            g.fill_rect(x, row_bounds.y, 1, row_bounds.height);
          } else if (delimiter_selected) {
            g.set_background_color(selection_background);
            // Sixel's draw_vline paints only the line pixels, so the separator
            // cell's background must be filled explicitly; on text the fill and
            // the line share the same background.
            g.fill_rect(x, row_bounds.y, 1, row_bounds.height);
          } else {
            g.set_background_color(row_color);
          }
          g.draw_vline(x, row_bounds.y, row_bounds.height);
        }
      }
    }

    if (horizontal_rule and horizontal_height > 0) {
      // The separator band lies outside every row band, so it keeps the table
      // background even under a selection.
      g.set_background_color(table_background);
      g.set_stroke(horizontal_rule->get_stroke());
      g.set_foreground_color(horizontal_rule->get_line_color());
      for (auto row = first_row; row + 1 < rows and row < last_row; ++row) {
        auto row_bounds = table.get_row_bounds(size_t(row));
        auto y = row_bounds.y + row_bounds.height;
        if (not g.hit_clip_rect(0, y, table.get_width(), horizontal_height)) {
          continue;
        }
        g.draw_hline(0, y + horizontal_height / 2, table.get_width());
      }
    }

    // Merged blocks are painted last so their fill covers the grid and the
    // covered rows' faces. Their own edge separators are restored by the
    // paint helper.
    for (auto index = size_t { 0 }; index < table.get_span_count(); ++index) {
      auto span = table.get_span_at(index);
      auto bounds = table.get_cell_bounds(span.row, span.column);
      if (bounds.empty() or not g.hit_clip_rect(bounds)) {
        continue;
      }
      auto row_selected = selected and selected->row == span.row;
      paint_body_cell(span.row, span.column, bounds, row_selected, true);
    }

    if (header_height > 0 and g.hit_clip_rect(0, header_top, table.get_width(), header_height)) {
      paint_header(g, table, header_top, header_height, columns);
    }
  }

  // One cell's content, already clipped and translated to the cell's origin.
  // TreeTable overrides this to paint the guides and handle of its tree
  // column before the renderer's text.
  virtual void paint_cell(Graphics &g, Table const &table, size_t row, size_t column, Rectangle const &cell_bounds, bool selected) const {
    auto const &value = table.get_value_at(row, column);
    auto text = table.get_text_at(row, column, value);
    auto has_focus = table.has_cell_focus();
    auto span = table.get_cell_span(row, column);
    table.get_cell_renderer(column)->paint_cell(g, //
        TableCellContext { table, { 0, 0, cell_bounds.width, cell_bounds.height }, table.get_cell_text_x(row, column), table.get_cell_text_width(row, column), row, column, value, text, selected, has_focus, span.horizontal, span.vertical });
  }

private:
  void focus_changed(FocusEvent &e);
  void editing_focus_lost(FocusEvent &e);
  void uninstall_editing_observer();
  std::optional<size_t> get_resize_column_at(int x) const;
  void begin_column_resize(size_t column, int x);
  void drag_column_resize(int x);
  void end_column_resize();
  void move_selection(int row_delta, int column_delta);

  void paint_header(Graphics &g, Table const &table, int header_top, int header_height, size_t columns) const {
    auto header_background = LookAndFeel::get<Color>(&table, "Table.HeaderBackgroundColor", Color { 64, 64, 64 });
    auto header_foreground = LookAndFeel::get<Color>(&table, "Table.HeaderForegroundColor", Color { WHITE_COLOR });
    auto focus_background = LookAndFeel::get<Color>(&table, "Table.HeaderFocusBackgroundColor", Color { 0, 0, 128 });
    auto focus_foreground = LookAndFeel::get<Color>(&table, "Table.HeaderFocusForegroundColor", Color { WHITE_COLOR });
    auto show_vertical_lines = table.is_vertical_lines_shown();
    auto vertical_border = show_vertical_lines ? LookAndFeel::get_border(&table, "Table.Grid.Vertical") : std::shared_ptr<Border> { };
    auto vertical_rule = dynamic_cast<LineBorder const *>(vertical_border.get());
    auto horizontal_border = LookAndFeel::get_border(&table, "Table.Grid.Horizontal");
    auto horizontal_rule = dynamic_cast<LineBorder const *>(horizontal_border.get());
    auto horizontal_height = table.get_horizontal_line_height();
    // The titles live in the first row of the band; a grid line below them is
    // part of the pinned band but not of the title band.
    auto row_height = table.get_row_height();
    auto cell_width = table.get_cell_width();
    auto padding = table.get_cell_padding();
    auto focused = table.is_header_focused() ? std::optional<size_t>(table.get_header_focused_column()) : std::nullopt;
    auto sort = table.get_sort_key();

    g.set_background_color(header_background);
    g.fill_rect(0, header_top, table.get_width(), header_height);

    for (auto column = size_t { 0 }; column < columns; ++column) {
      auto bounds = table.get_header_cell_bounds(column);
      if (bounds.empty() or not g.hit_clip_rect(bounds)) {
        continue;
      }
      auto column_focused = focused and *focused == column;
      auto title_graphics = g.create(Rectangle { bounds.x, bounds.y, std::max(1, bounds.width - (show_vertical_lines ? 1 : 0)), row_height });
      if (column_focused) {
        title_graphics->set_background_color(focus_background);
        title_graphics->fill_rect(0, 0, title_graphics->get_clip_rect().width, row_height);
      }
      title_graphics->set_foreground_color(column_focused ? focus_foreground : header_foreground);

      auto title = table.get_column_title(column);
      // A sorted column reserves the right padding cell for the direction
      // glyph; the title keeps the left padding and is clipped at the cell.
      auto title_width = std::max(0, bounds.width - 2 * padding - (sort and sort->column == column ? cell_width : 0));
      if (title_width > 0) {
        auto title_graphics_cell = title_graphics->create(padding, 0, title_width, row_height);
        title_graphics_cell->draw_string(title, 0, 0);
      }
      if (sort and sort->column == column) {
        auto glyph = sort->ascending ? Symbols::TRIANGLE_UP_POINTING_BLACK : Symbols::TRIANGLE_DOWN_POINTING_BLACK;
        title_graphics->draw_char(glyph, std::max(0, bounds.width - padding - cell_width - (show_vertical_lines ? 1 : 0)), 0);
      }

      if (show_vertical_lines and vertical_rule and column + 1 < columns) {
        auto x = table.get_column_x(column) + table.get_column_width(column) - 1;
        // The separator cell is inside this column's right padding, so it
        // takes the header's focused or normal background. The focused
        // column also owns the previous column's right separator, its left
        // edge, so both sides of the focus band match.
        auto separator_focused = focused and (*focused == column or *focused == column + 1);
        g.set_background_color(separator_focused ? focus_background : header_background);
        // As in the body, the pixel line does not fill its cell on sixel.
        if (separator_focused) {
          g.fill_rect(x, header_top, 1, row_height);
        }
        g.set_stroke(vertical_rule->get_stroke());
        g.set_foreground_color(vertical_rule->get_line_color());
        g.draw_vline(x, header_top, row_height);
      }
    }

    if (horizontal_rule and horizontal_height > 0) {
      g.set_background_color(header_background);
      g.set_stroke(horizontal_rule->get_stroke());
      g.set_foreground_color(horizontal_rule->get_line_color());
      g.draw_hline(0, header_top + row_height + horizontal_height / 2, table.get_width());
    }
  }
};

}
