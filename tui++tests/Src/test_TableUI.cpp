// Exercises the table's look-and-feel wiring: the text theme's Table
// defaults, both backends' delegates, the properties a Table installs from
// the theme, and a text-backend paint of the pinned header, the cells and the
// column separators around a selected cell.
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/Table.h>
#include <tui++/TreeTable.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TableUI.h>
#include <tui++/border/LineBorder.h>
#include <tui++/lookandfeel/TreeTableUI.h>
#include <tui++/lookandfeel/sixel/SixelLookAndFeel.h>
#include <tui++/lookandfeel/sixel/SixelTreeTableUI.h>
#include <tui++/lookandfeel/text/TextLookAndFeel.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <tui++/event/FocusEvent.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

void test_TableUI() {
  terminal.set_type("text");

  auto theme = laf::LookAndFeel::get_current_theme();
  auto background = theme->get<std::optional<Color>>("Table.BackgroundColor");
  auto foreground = theme->get<std::optional<Color>>("Table.ForegroundColor");
  CHECK(background.has_value());
  CHECK(foreground.has_value());
  CHECK(theme->get<bool>("Table.ShowVerticalLines", false));
  CHECK(not theme->get<bool>("Table.ShowHorizontalLines", true));

  // The selection and header colors are stored as plain Colors. The default
  // cannot match the stored color, so a lookup falls back only when the key
  // held no Color at all.
  auto no_color = [](Color const &color) {
    auto red = uint8_t(color.red() ^ 0xFF);
    return Color { red, color.green(), color.blue() };
  };
  for (auto key : { "Table.SelectionBackgroundColor", "Table.SelectionForegroundColor", "Table.HeaderBackgroundColor", "Table.HeaderForegroundColor", "Table.HeaderFocusBackgroundColor", "Table.HeaderFocusForegroundColor" }) {
    auto stored = theme->get<std::optional<Color>>(key);
    CHECK(stored.has_value());
    CHECK(theme->get<Color>(key, no_color(*stored)) == *stored);
  }
  for (auto key : { "Table.Grid.Vertical", "Table.Grid.Horizontal" }) {
    CHECK(std::dynamic_pointer_cast<LineBorder>(theme->get_border(key)));
  }

  // Each backend builds the same cell delegate; the tree table gets a true
  // sixel subclass for its pixel guides.
  auto text_table_ui = laf::TextLookAndFeel { }.create_table_ui(nullptr);
  CHECK(std::dynamic_pointer_cast<laf::TableUI>(text_table_ui));
  CHECK(not std::dynamic_pointer_cast<laf::TreeTableUI>(text_table_ui));
  auto sixel_table_ui = laf::SixelLookAndFeel(Dimension { 16, 32 }).create_table_ui(nullptr);
  CHECK(std::dynamic_pointer_cast<laf::TableUI>(sixel_table_ui));
  CHECK(not std::dynamic_pointer_cast<laf::TreeTableUI>(sixel_table_ui));

  auto text_tree_table_ui = laf::TextLookAndFeel { }.create_tree_table_ui(nullptr);
  CHECK(std::dynamic_pointer_cast<laf::TreeTableUI>(text_tree_table_ui));
  CHECK(not std::dynamic_pointer_cast<laf::SixelTreeTableUI>(text_tree_table_ui));
  auto sixel_tree_table_ui = laf::SixelLookAndFeel(Dimension { 16, 32 }).create_tree_table_ui(nullptr);
  CHECK(std::dynamic_pointer_cast<laf::SixelTreeTableUI>(sixel_tree_table_ui));

  // A table installs the theme's opaque flag and colors through its UI.
  auto table = make_component<Table>();
  static_cast<Component &>(*table).update_ui();
  CHECK(table->is_opaque());
  CHECK(table->get_background_color() == background);
  CHECK(table->get_foreground_color() == foreground);

  // The text delegate paints the header titles, the cell values and the
  // column separators. The capture follows test_TreeUI: show a real window
  // tree, re-emit it, and inspect the escape stream before the frame hides.
  auto model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "alpha", "1", "x" },
      { "beta", "2", "y" },
  });
  auto columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 8, { } },
      { "Size", 6, { } },
      { "Type", 6, { } },
  });

  // A table that turns the horizontal lines on reserves a separator band
  // between its rows (and under the header). The band is no part of a row:
  // the row keeps its height and the offset leaves room for the line.
  auto lined = make_component<Table>();
  lined->set_model(std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "one" },
      { "two" },
  }));
  lined->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> { { "A", 4, { } } }));
  CHECK(not lined->is_horizontal_lines_shown());
  lined->set_client_property("Table.ShowHorizontalLines", true);
  static_cast<Component &>(*lined).update_ui();
  CHECK(lined->is_horizontal_lines_shown());
  CHECK(lined->get_horizontal_line_height() == 1);
  CHECK(lined->get_header_height() == lined->get_row_height() + 1);
  CHECK(lined->get_row_y(1) == lined->get_row_y(0) + lined->get_row_height(0) + 1);

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);

  auto paint_table = make_component<Table>();
  paint_table->set_model(model);
  paint_table->set_column_model(columns);
  paint_table->sort_by_column(0);

  // The selected middle cell of the last row owns both adjacent separators:
  // the previous column's right separator (its left edge) and its own.
  auto table_background = Color { 250, 250, 250 };
  auto selection_background = Color { 1, 2, 3 };
  paint_table->set_background_color(table_background);
  paint_table->set_client_property("Table.SelectionBackgroundColor", selection_background);
  paint_table->select_cell(1, 1); // the middle cell of the last painted row
  pane->set_viewport_view(paint_table);

  frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();

  auto emitted = capture.str();
  auto glyph = [](Char const &c) {
    return std::string { std::string_view(c) };
  };
  for (auto text : { "Name", "Size", "Type", "alpha", "beta", "1", "2", "x", "y" }) {
    CHECK(emitted.find(text) != std::string::npos);
  }
  CHECK(emitted.find(glyph(Symbols::VERTICAL_LIGHT)) != std::string::npos);
  CHECK(emitted.find(glyph(Symbols::TRIANGLE_UP_POINTING_BLACK)) != std::string::npos);

  // The header has two separators, then each data row has two. The nearest
  // background SGR before a separator is the cell background it was drawn
  // with. Row 0 is not selected, so both of its separators must be the table
  // background even though the selected last row is painted after it. The
  // selected middle cell owns row 1's left and right separators, so both keep
  // the selection background; the left one used to stay table-colored.
  auto marker = std::string { "\x1b[48;2;" };
  auto background_before = [&](std::string const &stream, size_t position) -> std::optional<Color> {
    auto found = stream.rfind(marker, position);
    if (found == std::string::npos) {
      return std::nullopt;
    }
    auto red = 0, green = 0, blue = 0, consumed = 0;
    if (std::sscanf(stream.c_str() + found + marker.size(), "%d;%d;%dm%n", &red, &green, &blue, &consumed) != 3) {
      return std::nullopt;
    }
    return Color { uint8_t(red), uint8_t(green), uint8_t(blue) };
  };
  auto separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT));
  CHECK(separator != std::string::npos); // header, column 0
  separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT), separator + 1);
  CHECK(separator != std::string::npos); // header, column 1
  separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT), separator + 1);
  CHECK(separator != std::string::npos); // row 0, left
  CHECK(background_before(emitted, separator) == table_background);
  separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT), separator + 1);
  CHECK(separator != std::string::npos); // row 0, right
  CHECK(background_before(emitted, separator) == table_background);
  separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT), separator + 1);
  CHECK(separator != std::string::npos); // row 1, left
  CHECK(background_before(emitted, separator) == selection_background);
  separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT), separator + 1);
  CHECK(separator != std::string::npos); // row 1, right
  CHECK(background_before(emitted, separator) == selection_background);

  // With row selection on, the selected row is one band and the focused cell
  // keeps a brighter face; both of its separators follow the cell. The face
  // needs the body focus, so the table has to be the focus owner.
  auto focus_background = Color { 4, 5, 6 };
  capture.str("");
  paint_table->set_row_selection_enabled(true);
  paint_table->set_client_property("Table.FocusCellBackgroundColor", focus_background);
  paint_table->request_focus(FocusEvent::Cause::ACTIVATION);
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  CHECK(paint_table->has_cell_focus());
  screen.repaint_damaged();
  auto row_stream = capture.str();

  // The selected row's outer cells keep the row's selection face; the cell
  // under the cursor takes the focus face.
  auto beta = row_stream.find("beta");
  CHECK(beta != std::string::npos);
  CHECK(background_before(row_stream, beta) == selection_background);
  auto y = row_stream.find("y", beta);
  CHECK(y != std::string::npos);
  CHECK(background_before(row_stream, y) == selection_background);
  auto focus_marker = row_stream.find("\x1b[48;2;4;5;6m", beta);
  CHECK(focus_marker != std::string::npos);
  CHECK(focus_marker < y);

  // The text screen emits only the changed cells, so the stream holds the
  // selected row alone. Its two separators are the focused cell's edges and
  // take its face; the row's outer cells keep the selection face.
  auto row_separator = row_stream.find(glyph(Symbols::VERTICAL_LIGHT));
  CHECK(row_separator != std::string::npos); // the focused cell's left edge
  CHECK(background_before(row_stream, row_separator) == focus_background);
  row_separator = row_stream.find(glyph(Symbols::VERTICAL_LIGHT), row_separator + 1);
  CHECK(row_separator != std::string::npos); // the focused cell's right edge
  CHECK(background_before(row_stream, row_separator) == focus_background);
  paint_table->set_row_selection_enabled(false);
  screen.repaint_damaged();

  // While a cell is edited, both of its separators are painted with the normal
  // background: the editor leaves the delimiter cell uncovered and the table
  // neither highlights nor fills over it. The last two separators in the
  // row-major stream are the edited last row's left and right edges.
  capture.str("");
  paint_table->start_editing(1, 1);
  CHECK(paint_table->is_editing());
  screen.repaint_damaged();
  auto edited_stream = capture.str();
  auto right_separator = edited_stream.rfind(glyph(Symbols::VERTICAL_LIGHT));
  CHECK(right_separator != std::string::npos); // row 1, right
  CHECK(background_before(edited_stream, right_separator) == table_background);
  auto left_separator = right_separator > 0 ? edited_stream.rfind(glyph(Symbols::VERTICAL_LIGHT), right_separator - 1) : std::string::npos;
  CHECK(left_separator != std::string::npos); // row 1, left
  CHECK(background_before(edited_stream, left_separator) == table_background);
  paint_table->stop_editing(false);
  screen.repaint_damaged();

  // Moving the selection to the last column of row 0 must repaint that cell's
  // left separator, which belongs to the previous column and is outside the
  // cell's own bounds. A damage that omits it leaves the old table background
  // there while the right edge updates.
  capture.str("");
  paint_table->select_cell(0, 2);
  screen.repaint_damaged();
  auto incremental = capture.str();

  // Clearing the sort drops the header's direction triangle.
  capture.str("");
  paint_table->clear_sort();
  screen.repaint_damaged();
  auto cleared_stream = capture.str();

  // A wrapping column paints every wrapped line: the explicit 7-cell column
  // leaves 4 content cells, so "one two" takes two lines top to bottom.
  auto wrapped_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "W", 7, { } },
      { "S", 3, { } },
  });
  wrapped_columns->set_column_wrap(0, true);
  auto wrapped_table = make_component<Table>();
  wrapped_table->set_model(std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "one two", "x" },
  }));
  wrapped_table->set_column_model(wrapped_columns);
  pane->set_viewport_view(wrapped_table);
  frame->validate();
  capture.str("");
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  auto wrapped_stream = capture.str();
  auto first_line = wrapped_stream.find("one");
  auto second_line = wrapped_stream.find("two");
  CHECK(first_line != std::string::npos);
  CHECK(second_line != std::string::npos);
  CHECK(first_line < second_line);

  // A table with the horizontal lines on paints them between the rows and in
  // the header band.
  pane->set_viewport_view(lined);
  frame->validate();
  capture.str("");
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  auto lined_stream = capture.str();
  CHECK(lined_stream.find(glyph(Symbols::HORIZONTAL_LIGHT)) != std::string::npos);

  // A weighted column paints within the width the allocation gives it: the
  // header and the fixed cell keep their whole text while the flexible cell
  // is clipped to its share. A small frame keeps the flexible share below the
  // cell's ten characters.
  frame->set_visible(false);
  auto weighted_frame = make_component<Frame>();
  weighted_frame->set_size(Dimension { 18, 5 });
  auto weighted_table = make_component<Table>();
  auto weighted_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Flex", 0, { } },
      { "Fix", 8, { } },
  });
  weighted_columns->set_column_weight(0, 1.0);
  weighted_table->set_model(std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "ABCDEFGHIJ", "fix" },
  }));
  weighted_table->set_column_model(weighted_columns);
  weighted_frame->add(weighted_table);
  weighted_frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  auto weighted_stream = capture.str();
  CHECK(weighted_table->get_column_width(0) < 13 * weighted_table->get_cell_width());
  CHECK(weighted_stream.find("Flex") != std::string::npos);
  CHECK(weighted_stream.find("Fix") != std::string::npos);
  CHECK(weighted_stream.find("fix") != std::string::npos);
  CHECK(weighted_stream.find("ABC") != std::string::npos);
  CHECK(weighted_stream.find("ABCDEFGHIJ") == std::string::npos);
  weighted_frame->set_visible(false);
  std::cout.rdbuf(old_cout);

  auto selection_separator = false;
  for (auto found = incremental.find(glyph(Symbols::VERTICAL_LIGHT)); found != std::string::npos; found = incremental.find(glyph(Symbols::VERTICAL_LIGHT), found + 1)) {
    if (background_before(incremental, found) == selection_background) {
      selection_separator = true;
    }
  }
  CHECK(selection_separator);
  CHECK(cleared_stream.find(glyph(Symbols::TRIANGLE_UP_POINTING_BLACK)) == std::string::npos);
  CHECK(cleared_stream.find(glyph(Symbols::TRIANGLE_DOWN_POINTING_BLACK)) == std::string::npos);
}
