// Exercises the table's look-and-feel wiring: the text theme's Table
// defaults, both backends' delegates, the properties a Table installs from
// the theme, and a text-backend paint of the pinned header, the cells and the
// column separators.
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/Table.h>
#include <tui++/TreeTable.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TableUI.h>
#include <tui++/lookandfeel/TreeTableUI.h>
#include <tui++/lookandfeel/sixel/SixelLookAndFeel.h>
#include <tui++/lookandfeel/sixel/SixelTreeTableUI.h>
#include <tui++/lookandfeel/text/TextLookAndFeel.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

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

  // The selection, header and grid colors are stored as plain Colors. The
  // default cannot match the stored color, so a lookup falls back only when
  // the key held no Color at all.
  auto no_color = [](Color const &color) {
    auto red = uint8_t(color.red() ^ 0xFF);
    return Color { red, color.green(), color.blue() };
  };
  for (auto key : { "Table.SelectionBackground", "Table.SelectionForeground", "Table.HeaderBackgroundColor", "Table.HeaderForegroundColor", "Table.HeaderFocusBackgroundColor", "Table.HeaderFocusForegroundColor", "Table.GridColor" }) {
    auto stored = theme->get<std::optional<Color>>(key);
    CHECK(stored.has_value());
    CHECK(theme->get<Color>(key, no_color(*stored)) == *stored);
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
  // column separator. The capture follows test_TreeUI: show a real window
  // tree, re-emit it, and inspect the escape stream before the frame hides.
  auto model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "alpha", "1" },
      { "beta", "2" },
  });
  auto columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 8, { } },
      { "Size", 6, { } },
  });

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

  // A selected last row used to leave its selection background on every
  // separator because the delimiter pass reused the last row's background.
  auto table_background = Color { 250, 250, 250 };
  auto selection_background = Color { 1, 2, 3 };
  paint_table->set_background_color(table_background);
  paint_table->set_client_property("Table.SelectionBackground", selection_background);
  paint_table->select_cell(1, 0); // the last painted row
  pane->set_viewport_view(paint_table);

  frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  frame->set_visible(false);
  std::cout.rdbuf(old_cout);

  auto emitted = capture.str();
  auto glyph = [](Char const &c) {
    return std::string { std::string_view(c) };
  };
  for (auto text : { "Name", "Size", "alpha", "beta", "1", "2" }) {
    CHECK(emitted.find(text) != std::string::npos);
  }
  CHECK(emitted.find(glyph(Symbols::VERTICAL_LIGHT)) != std::string::npos);
  CHECK(emitted.find(glyph(Symbols::TRIANGLE_UP_POINTING_BLACK)) != std::string::npos);

  // The header has one separator, then each data row has one. The nearest
  // background SGR before a separator is the cell background it was drawn
  // with. Row 0 is not selected, so its separator must be the table
  // background even though the selected last row is painted after it; the
  // selected row's own separator keeps the selection background.
  auto marker = std::string { "\x1b[48;2;" };
  auto background_before = [&](size_t position) -> std::optional<Color> {
    auto found = emitted.rfind(marker, position);
    if (found == std::string::npos) {
      return std::nullopt;
    }
    auto red = 0, green = 0, blue = 0, consumed = 0;
    if (std::sscanf(emitted.c_str() + found + marker.size(), "%d;%d;%dm%n", &red, &green, &blue, &consumed) != 3) {
      return std::nullopt;
    }
    return Color { uint8_t(red), uint8_t(green), uint8_t(blue) };
  };
  auto separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT));
  CHECK(separator != std::string::npos); // header
  separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT), separator + 1);
  CHECK(separator != std::string::npos); // row 0
  auto row_0_background = background_before(separator);
  CHECK(row_0_background == table_background);
  separator = emitted.find(glyph(Symbols::VERTICAL_LIGHT), separator + 1);
  CHECK(separator != std::string::npos); // row 1
  auto row_1_background = background_before(separator);
  CHECK(row_1_background == selection_background);
}
