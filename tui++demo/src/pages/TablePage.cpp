// The table pages: the `Table` node is a 24-row file table, and its children
// are the 18-node project tree table (`Tree table`) and the four-row layout
// table (`Cell spans`). Each page fixes its view; View toggles the grid and
// row selection, Columns resizes and restores the order on the file and tree
// tables, and Rows weights the cell-spans table's heights. The status line
// follows the cell, sort key, header focus, expansion and backend.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CellFormat.h>
#include <tui++/CellValue.h>
#include <tui++/Char.h>
#include <tui++/CheckBox.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/Color.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Table.h>
#include <tui++/TextMetrics.h>
#include <tui++/TreeTable.h>
#include <tui++/table/CheckBoxCellEditor.h>
#include <tui++/table/ComboBoxCellEditor.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/table/DefaultTreeTableModel.h>
#include <tui++/table/DefaultTreeTableNode.h>
#include <tui++/table/TableCellRenderer.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/TableSelectionEvent.h>
#include <tui++/event/TreeExpansionEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TableUI.h>
#include <tui++/lookandfeel/TreeTableUI.h>
#include <tui++/lookandfeel/sixel/SixelLookAndFeel.h>
#include <tui++/lookandfeel/sixel/SixelTreeTableUI.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <charconv>
#include <compare>
#include <cstddef>
#include <cstdio>
#include <format>
#include <functional>
#include <iterator>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {
namespace {

// The status panel under the pane. The text is recomputed after a selection,
// sort, header-focus, expansion or model change; the panel repaints only when
// the string actually changed.
class StatusLine: public Panel {
public:
  std::function<std::string()> text;

  void refresh() {
    auto current = this->text ? this->text() : std::string { };
    if (current != this->last) {
      this->last = std::move(current);
      repaint();
    }
  }

protected:
  void paint(Graphics &g) override {
    Panel::paint(g);
    auto foreground = get_foreground_color();
    if (foreground) {
      g.set_foreground_color(foreground);
    }
    // The status is one cell tall: cut it at the line's last whole column
    // (columns on the text screen, pixels divided by the glyph width on the
    // sixel screen).
    auto metrics = screen.get_text_metrics();
    auto columns = get_width() / std::max(1, metrics->get_char_width('M'));
    auto text = this->last;
    if (int(text.size()) > columns) {
      text.resize(std::size_t(std::max(0, columns)));
    }
    g.draw_string(text, 0, 0);
  }

private:
  std::string last;
};

// The demo's Size renderer: the text is right-aligned inside the cell, so the
// numeric sizes line up under the header. The clipping and the background are
// the look-and-feel's; the renderer only places the text.
class SizeCellRenderer final: public TableCellRenderer {
public:
  void paint_cell(Graphics &g, TableCellContext const &context) const override {
    auto metrics = screen.get_text_metrics();
    auto width = metrics ? metrics->get_width(context.text) : 0;
    auto x = std::max(0, context.cell_bounds.width - context.text_x - width);
    g.draw_string(context.text, x, 0);
  }
};

// The demo's Type renderer: the text is tinted by the kind of file. A
// selected cell keeps the look-and-feel's selection foreground for contrast.
class TypeCellRenderer final: public TableCellRenderer {
public:
  void paint_cell(Graphics &g, TableCellContext const &context) const override {
    auto foreground = g.get_foreground_color();
    if (not context.selected) {
      if (context.text == "dir" or context.text == "docs") {
        g.set_foreground_color(Color { 110, 180, 255 });
      } else if (context.text == "source" or context.text == "script") {
        g.set_foreground_color(Color { 130, 220, 150 });
      } else if (context.text == "test") {
        g.set_foreground_color(Color { 230, 190, 120 });
      } else {
        g.set_foreground_color(Color { 190, 190, 205 });
      }
    }
    g.draw_string(context.text, context.text_x, 0);
    g.set_foreground_color(foreground);
  }
};

// The demo's Watched renderer: a boolean cell paints as a checked or empty
// box; any other value falls back to its text.
class WatchedCellRenderer final: public TableCellRenderer {
public:
  void paint_cell(Graphics &g, TableCellContext const &context) const override {
    if (auto watched = context.value.get_if<bool>()) {
      g.draw_string(*watched ? "[x]" : "[ ]", context.text_x, 0);
    } else {
      g.draw_string(context.text, context.text_x, 0);
    }
  }
};

// The Watched column's editor: the check box sits where the X of the view
// mode's [x] is. The renderer uses three cells ([ x ]); the indicator is
// centered in its own two-cell column, so the content starts half a glyph
// column past the cell's text origin (rounded up in character cells) and the
// glyph lands on the X. The margin follows a live backend switch through
// update_bounds.
class WatchedCellEditor final: public CheckBoxCellEditor {
public:
  void update_bounds() override {
    CheckBoxCellEditor::update_bounds();
    if (auto table = get_table(); table and get_cell() and get_check_box()) {
      auto cell = *get_cell();
      auto glyph = table->get_cell_width();
      auto left = table->get_cell_text_x(cell.row, cell.column) + (glyph + 1) / 2;
      get_check_box()->set_margin(Insets { 0, left, 0, 0 });
    }
  }
};

// The Modified column's value: a typed date, with its own text and order.
struct Date {
  int year;
  int month;
  int day;
  bool operator==(Date const &) const = default;
  auto operator<=>(Date const &) const = default;
};

// The Modified column's format: a YYYY-MM-DD text, the same form parsed back
// and the date's own order.
CellFormat date_format() {
  auto parse = [](std::string_view text) -> std::optional<Date> {
    if (text.size() != 10 or text[4] != '-' or text[7] != '-') {
      return std::nullopt;
    }
    auto date = Date { };
    auto field = [text](std::size_t offset, std::size_t width, int &value) {
      if (text[offset] < '0' or text[offset] > '9') {
        return false;
      }
      auto first = text.data() + offset;
      auto result = std::from_chars(first, first + width, value);
      return result.ec == std::errc { } and result.ptr == first + width;
    };
    if (not field(0, 4, date.year) or not field(5, 2, date.month) or not field(8, 2, date.day)) {
      return std::nullopt;
    }
    if (date.month < 1 or date.month > 12 or date.day < 1 or date.day > 31) {
      return std::nullopt;
    }
    return date;
  };
  return cell_format_of<Date>(
      [](Date const &date, std::string &out) {
        std::format_to(std::back_inserter(out), "{:04}-{:02}-{:02}", date.year, date.month, date.day);
      },
      std::move(parse),
      [](Date const &left, Date const &right) { return left <=> right; });
}

// The tree-table root and the branch the demo opens before the first paint.
struct ProjectTable {
  std::shared_ptr<DefaultTreeTableNode> root;
  std::shared_ptr<DefaultTreeTableNode> src;
};

ProjectTable make_project_table() {
  auto node = [](std::string text, std::string type, std::string size) {
    auto result = make_tree_table_node(std::move(text));
    result->set_value(1, std::move(type));
    result->set_value(2, std::move(size));
    return result;
  };

  auto root = node("tui++", "dir", "18");
  auto src = node("src", "dir", "6");

  auto table = node("table", "dir", "3");
  table->add(node("Table.cpp", "source", "38K"));
  table->add(node("TreeTable.cpp", "source", "14K"));
  table->add(node("TableColumn.cpp", "source", "6K"));
  src->add(table);

  auto tree = node("tree", "dir", "2");
  tree->add(node("Tree.cpp", "source", "27K"));
  tree->add(node("TreeNode.cpp", "source", "8K"));
  src->add(tree);
  src->add(node("main.cpp", "source", "4K"));
  src->add(node("app.cpp", "source", "12K"));
  root->add(src);

  auto include = node("include", "dir", "2");
  include->add(node("Table.h", "header", "9K"));
  include->add(node("TreeTable.h", "header", "5K"));
  root->add(include);

  auto docs = node("docs", "dir", "2");
  docs->add(node("guide.md", "docs", "11K"));
  docs->add(node("tables.md", "docs", "7K"));
  root->add(docs);

  root->add(node("README.md", "docs", "3K"));

  return { root, src };
}

// A Table/TreeTable that reports every gesture the status line follows. The
// header focus and the sort key change inside the look-and-feel delegate and
// fire no event of their own, so the demo refreshes after the delegate has
// handled the gesture.
class DemoTable final: public Table {
public:
  std::function<void()> interaction;

protected:
  std::shared_ptr<laf::ComponentUI> create_ui() override;
};

class DemoTableUI final: public laf::TableUI {
  void notify() {
    auto &table = static_cast<DemoTable &>(*this->table);
    if (table.interaction) {
      table.interaction();
    }
  }

protected:
  void key_pressed(KeyEvent &e) override {
    TableUI::key_pressed(e);
    notify();
  }

  void mouse_pressed(MousePressEvent &e) override {
    TableUI::mouse_pressed(e);
    notify();
  }

  void mouse_clicked(MouseClickEvent &e) override {
    TableUI::mouse_clicked(e);
    notify();
  }
};

std::shared_ptr<laf::ComponentUI> DemoTable::create_ui() {
  return std::make_shared<DemoTableUI>();
}

class DemoTreeTable final: public TreeTable {
public:
  std::function<void()> interaction;

protected:
  std::shared_ptr<laf::ComponentUI> create_ui() override;
};

template<typename Base>
class DemoTreeTableUI final: public Base {
  void notify() {
    auto &table = static_cast<DemoTreeTable &>(*this->table);
    if (table.interaction) {
      table.interaction();
    }
  }

protected:
  void key_pressed(KeyEvent &e) override {
    Base::key_pressed(e);
    notify();
  }

  void mouse_pressed(MousePressEvent &e) override {
    Base::mouse_pressed(e);
    notify();
  }

  void mouse_clicked(MouseClickEvent &e) override {
    Base::mouse_clicked(e);
    notify();
  }
};

std::shared_ptr<laf::ComponentUI> DemoTreeTable::create_ui() {
  if (dynamic_cast<laf::SixelLookAndFeel const *>(laf::LookAndFeel::get_current().get())) {
    return std::make_shared<DemoTreeTableUI<laf::SixelTreeTableUI>>();
  }
  return std::make_shared<DemoTreeTableUI<laf::TreeTableUI>>();
}

enum class View {
  TABLE,
  TREE,
  LAYOUT,
};

struct DemoState {
  std::shared_ptr<DemoTable> table;
  std::shared_ptr<DemoTreeTable> tree_table;
  std::shared_ptr<Table> layout_table;
  std::shared_ptr<ScrollPane> pane;
  std::shared_ptr<StatusLine> status;
  std::string backend;
  View view = View::TABLE;
  bool grid_on = true;
  bool row_selection_on = true;
  bool proportional_on = true;
  bool rows_proportional_on = true;
};

std::shared_ptr<Table> active_table(DemoState const &state) {
  switch (state.view) {
  case View::TREE:
    return state.tree_table;
  case View::LAYOUT:
    return state.layout_table;
  case View::TABLE:
    break;
  }
  return state.table;
}

std::string status_text(DemoState const &state) {
  auto table = active_table(state);
  auto view_name = state.view == View::TREE ? "tree table" : state.view == View::LAYOUT ? "cell spans" : "table";
  auto text = "view: " + std::string(view_name);

  if (auto selected = table->get_selection_model()->get_selected_cell()) {
    text += "  cell: r" + std::to_string(selected->row + 1) + "c" + std::to_string(selected->column + 1);
    text += " '";
    text.append(table->get_text_at(selected->row, selected->column, table->get_value_at(selected->row, selected->column)));
    text += "'";
  } else {
    text += "  cell: (none)";
  }

  if (table->is_sortable()) {
    if (auto key = table->get_sort_key()) {
      text += "  sort: " + std::string(table->get_column_title(key->column)) + (key->ascending ? " asc" : " desc");
    } else {
      text += "  sort: none";
    }
  } else {
    text += "  sort: n/a";
  }

  if (table->is_header_focused()) {
    text += "  header: " + std::string(table->get_column_title(table->get_header_focused_column()));
  } else {
    text += "  header: none";
  }

  if (state.view == View::TREE) {
    auto expanded = 0;
    for (auto row = std::size_t { 0 }; row < state.tree_table->get_row_count(); ++row) {
      auto node = state.tree_table->get_node_at_row(row);
      if (node and not node->is_leaf() and state.tree_table->is_expanded(node)) {
        ++expanded;
      }
    }
    text += "  rows: " + std::to_string(state.tree_table->get_row_count()) + "  expanded: " + std::to_string(expanded);
  }

  text += "  backend: " + state.backend;
  return text;
}

// The status line is one cell high. The table measures itself from the active
// metrics, so only the panel's height has to be reapplied after a switch.
void apply_metric_sizes(DemoState const &state) {
  auto metrics = screen.get_text_metrics();
  state.status->set_preferred_size(Dimension { 0, metrics->get_line_height() });
}


// Columns > Wider/Narrower: resize the header-focused column, else the column
// of the selected cell. The table adjusts a weighted column's share and pins a
// fixed or content column to its new width.
void adjust_column_width(DemoState &state, int delta) {
  auto table = active_table(state);
  auto column = table->is_header_focused() //
      ? table->get_header_focused_column()
      : table->get_selection_model()->get_selected_cell().value_or(TableCell { }).column;
  if (column >= table->get_column_count()) {
    return;
  }
  table->resize_column(column, delta);
  state.status->refresh();
}

// Columns > Proportional Width: weight the first and last columns of both
// data tables and leave the middle columns fixed, so Wider/Narrower moves
// their ratio.
void apply_proportional_column_width(DemoState &state) {
  auto enabled = state.proportional_on;
  for (auto &&table : { std::static_pointer_cast<Table>(state.table), std::static_pointer_cast<Table>(state.tree_table) }) {
    auto columns = table->get_column_model();
    for (auto column = size_t { 0 }; column < columns->get_column_count(); ++column) {
      auto weight = enabled and (column == 0 or column + 1 == columns->get_column_count()) ? (column == 0 ? 2.0 : 1.0) : 0.0;
      columns->set_column_weight(column, weight);
    }
  }
  state.status->refresh();
}

// Rows > Proportional Height: the layout table's two middle rows share its
// spare height in a 2:1 ratio; the header and footer keep their fixed lines.
void apply_proportional_row_height(DemoState &state) {
  auto enabled = state.rows_proportional_on;
  auto model = state.layout_table->get_model();
  for (auto row = size_t { 0 }; row < state.layout_table->get_row_count(); ++row) {
    auto rule = model->get_row_rule(row);
    auto flexible = row == 1 or row == 2;
    rule.weight = enabled and flexible ? (row == 1 ? 2.0 : 1.0) : 0.0;
    model->set_row_rule(row, rule);
  }
  state.status->refresh();
}

// View > Grid: the look-and-feel consults a client property before the theme,
// so one bool on each table turns the vertical separators off and on.
void apply_grid(DemoState &state) {
  auto visible = state.grid_on;
  for (auto &&table : { std::static_pointer_cast<Table>(state.table), std::static_pointer_cast<Table>(state.tree_table), std::static_pointer_cast<Table>(state.layout_table) }) {
    table->set_client_property("Table.ShowVerticalLines", visible);
    table->repaint();
  }
  state.status->refresh();
}

// View > Row selection: one band per row instead of one face per cell; the
// cell under the cursor keeps a brighter shade of the band.
void apply_row_selection(DemoState &state) {
  auto enabled = state.row_selection_on;
  for (auto &&table : { std::static_pointer_cast<Table>(state.table), std::static_pointer_cast<Table>(state.tree_table), std::static_pointer_cast<Table>(state.layout_table) }) {
    table->set_row_selection_enabled(enabled);
    table->repaint();
  }
  state.status->refresh();
}

class TablePage final: public DemoPage {
public:
  explicit TablePage(View view) :
      initial(view) {
  }

  std::string get_title() const override {
    switch (this->initial) {
    case View::TREE:
      return "Tree table";
    case View::LAYOUT:
      return "Cell spans";
    case View::TABLE:
      break;
    }
    return "Table";
  }

  std::vector<std::string> description() const override {
    switch (this->initial) {
    case View::TREE:
      return {
        "TreeTable: a project hierarchy in table cells, expanded with Right and",
        "collapsed with Left; the same selection, sort and in-place editors.",
      };
    case View::LAYOUT:
      return {
        "A layout table: fixed and weighted rows, merged cells (spans) and",
        "alignments, with Rows > Proportional Height sharing the spare height.",
      };
    case View::TABLE:
      break;
    }
    return {
      "A 24-row file table: sorting, header focus and reordering, per-column",
      "renderers, in-place editors and proportional column widths.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto state = this->state;
    auto menus = std::vector<std::shared_ptr<Menu>> { };

    auto edit = make_component<Menu>("Edit");
    edit->set_mnemonic('E');
    add_item(edit, "Rename", 'R', [this] {
      if (this->state) {
        active_table(*this->state)->start_editing();
      }
    });
    menus.push_back(edit);

    auto view = make_component<Menu>("View");
    view->set_mnemonic('V');
    add_check_item(view, "Grid", 'G', state->grid_on, [this](bool selected) {
      if (this->state) {
        this->state->grid_on = selected;
        apply_grid(*this->state);
      }
    });
    add_check_item(view, "Row selection", 'R', state->row_selection_on, [this](bool selected) {
      if (this->state) {
        this->state->row_selection_on = selected;
        apply_row_selection(*this->state);
      }
    });
    menus.push_back(view);

    if (this->initial != View::LAYOUT) {
      auto columns = make_component<Menu>("Columns");
      columns->set_mnemonic('C');
      add_item(columns, "Wider", 'W', [this] {
        if (this->state) {
          adjust_column_width(*this->state, 2);
        }
      });
      add_item(columns, "Narrower", 'N', [this] {
        if (this->state) {
          adjust_column_width(*this->state, -2);
        }
      });
      add_check_item(columns, "Proportional Width", 'P', state->proportional_on, [this](bool selected) {
        if (this->state) {
          this->state->proportional_on = selected;
          apply_proportional_column_width(*this->state);
        }
      });
      columns->add_separator();
      add_item(columns, "Restore Original Order", 'O', [this] {
        if (this->state) {
          active_table(*this->state)->clear_sort();
          this->state->status->refresh();
        }
      });
      menus.push_back(columns);
    }

    if (this->initial == View::LAYOUT) {
      auto rows = make_component<Menu>("Rows");
      rows->set_mnemonic('R');
      add_check_item(rows, "Proportional Height", 'P', state->rows_proportional_on, [this](bool selected) {
        if (this->state) {
          this->state->rows_proportional_on = selected;
          apply_proportional_row_height(*this->state);
        }
      });
      menus.push_back(rows);
    }

    return menus;
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->state = std::make_shared<DemoState>();
    this->state->backend = get_backend();
    this->state->view = this->initial;

    auto table = make_component<DemoTable>();
    this->state->table = table;
    table->set_name("file table");

    auto const names = std::vector<std::string> {
      "CMakeLists.txt", "build.sh", "README.md", "Table.h", "TreeTable.h", "Table.cpp",
      "TreeTable.cpp", "TableColumnModel.h", "DefaultTableModel.h", "DefaultTreeTableModel.h",
      "DefaultTreeTableNode.h", "TableCellRenderer.cpp", "TableCellEditor.cpp", "TableUI.h",
      "TreeTableUI.h", "test_Table.cpp", "test_TreeTable.cpp", "test_TableUI.cpp",
      "guide.md", "layout.md", "look_and_feel.md", "scroll_pane.cpp", "menu.cpp", "theme.cpp",
    };
    auto const types = std::vector<std::string> {
      "script", "script", "docs", "header", "header", "source", "source", "header", "header",
      "header", "header", "source", "source", "header", "header", "test", "test", "test",
      "docs", "docs", "docs", "source", "source", "source",
    };
    auto const statuses = std::vector<std::string> {
      "done", "open", "done", "busy", "open", "busy", "open", "done", "paused", "done",
      "open", "done", "busy", "paused", "open", "busy", "done", "paused", "done", "open",
      "done", "busy", "paused", "open",
    };
    auto rows = std::vector<std::vector<CellValue>> { };
    for (auto i = size_t { 0 }; i != names.size(); ++i) {
      rows.push_back({
        names[i],
        types[i],
        int(2048 + i * 1536),
        Date { 2026, 11, 2 + int(i % 20) },
        (i % 3) == 1,
        statuses[i],
      });
    }
    auto table_model = std::make_shared<DefaultTableModel>(std::move(rows));
    table_model->set_column_format(3, date_format());
    table->set_model(table_model);

    auto status_editor = std::make_shared<ComboBoxCellEditor>(std::vector<ComboBoxCellEditor::Item> {
      { "open", "open" },
      { "busy", "busy" },
      { "done", "done" },
      { "paused", "paused" },
    });
    auto watched_editor = std::make_shared<WatchedCellEditor>();
    table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      TableColumn { "Name", 26, { } },
      TableColumn { "Type", 9, std::make_shared<TypeCellRenderer>() },
      TableColumn { "Size", 8, std::make_shared<SizeCellRenderer>() },
      TableColumn { "Modified", 12, { } },
      TableColumn { "Watched", 9, std::make_shared<WatchedCellRenderer>(), TableColumn::UNASSIGNED_MODEL_COLUMN, watched_editor },
      TableColumn { "Status", 10, { }, TableColumn::UNASSIGNED_MODEL_COLUMN, status_editor },
    }));
    table->set_sort_cycle_including_original_order(true);

    auto tree_table = make_component<DemoTreeTable>();
    this->state->tree_table = tree_table;
    tree_table->set_name("project tree table");
    auto type_editor = std::make_shared<ComboBoxCellEditor>(std::vector<ComboBoxCellEditor::Item> {
      { "dir", "dir" }, { "source", "source" }, { "header", "header" }, { "test", "test" },
      { "docs", "docs" }, { "script", "script" }, { "data", "data" }, { "tool", "tool" },
    });
    tree_table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      TableColumn { "Name", 24, { } },
      TableColumn { "Type", 9, std::make_shared<TypeCellRenderer>(), TableColumn::UNASSIGNED_MODEL_COLUMN, type_editor },
      TableColumn { "Size", 8, std::make_shared<SizeCellRenderer>() },
    }));
    auto project = make_project_table();
    tree_table->set_tree_table_model(std::make_shared<DefaultTreeTableModel>(project.root));
    tree_table->set_tree_column(0);
    tree_table->set_expanded(project.src, true);

    auto layout_table = make_component<Table>();
    this->state->layout_table = layout_table;
    layout_table->set_name("layout table");
    auto layout_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "Header", "fixed 1", "keeps one line" },
      { "Body", "weight 2", "shares the pane height" },
      { "Body", "weight 1", "shares the pane height" },
      { "Footer", "fixed 2, keeps two lines", "" },
    });
    layout_model->set_row_rule(0, TableRow { 1, 0 });
    layout_model->set_row_rule(1, TableRow { 1, 2 });
    layout_model->set_row_rule(2, TableRow { 1, 1 });
    layout_model->set_row_rule(3, TableRow { 2, 0 });
    layout_model->set_cell_span(TableSpan { 1, 0, 2, 1, HorizontalAlignment::CENTER, VerticalAlignment::CENTER });
    layout_model->set_cell_span(TableSpan { 3, 1, 1, 2, HorizontalAlignment::RIGHT, VerticalAlignment::TOP });
    layout_table->set_model(layout_model);
    auto layout_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      TableColumn { "Section", 10, { } },
      TableColumn { "Rule", 10, { } },
      TableColumn { "Note", 24, { } },
    });
    layout_columns->set_column_weight(2, 1.0);
    layout_table->set_column_model(layout_columns);

    auto pane = make_component<ScrollPane>();
    this->state->pane = pane;
    pane->set_name("table scroll pane");
    pane->set_background_color(Color { 10, 12, 18 });
    pane->set_viewport_view(active_table(*this->state));
    add(pane, BorderLayout::CENTER);

    auto status = make_component<StatusLine>();
    this->state->status = status;
    status->set_background_color(Color { 8, 10, 15 });
    status->set_foreground_color(Color { 130, 140, 160 });
    status->set_name("status line");
    apply_metric_sizes(*this->state);
    add(status, BorderLayout::SOUTH);

    status->text = [weak_state = std::weak_ptr<DemoState> { this->state }] {
      auto state = weak_state.lock();
      return state ? status_text(*state) : std::string { };
    };
    for (auto &&view : { std::static_pointer_cast<Table>(table), std::static_pointer_cast<Table>(tree_table), std::static_pointer_cast<Table>(layout_table) }) {
      view->get_selection_model()->add_listener([status](TableSelectionEvent &) {
        status->refresh();
      });
      view->add_listener({ FocusEvent::FOCUS_GAINED, FocusEvent::FOCUS_LOST }, [status](FocusEvent &) {
        status->refresh();
      });
    }
    table->get_model()->add_listener([status](ChangeEvent &) {
      status->refresh();
    });
    layout_table->get_model()->add_listener([status](ChangeEvent &) {
      status->refresh();
    });
    tree_table->get_tree_table_model()->add_listener([status](ChangeEvent &) {
      status->refresh();
    });
    tree_table->add_listener([status](TreeExpansionEvent &) {
      status->refresh();
    });
    table->interaction = [status] {
      status->refresh();
    };
    tree_table->interaction = [status] {
      status->refresh();
    };

    apply_row_selection(*this->state);
    apply_proportional_column_width(*this->state);
    apply_proportional_row_height(*this->state);
    apply_grid(*this->state);
    table->select_cell(0, 0);
    tree_table->select_cell(0, 0);
    status->refresh();
  }

  void apply_backend() override {
    if (this->state) {
      this->state->backend = get_backend();
      apply_metric_sizes(*this->state);
      this->state->status->refresh();
    }
  }

private:
  View initial;
  std::shared_ptr<DemoState> state;
};

}

std::shared_ptr<DemoPage> make_table_page() {
  return make_component<TablePage>(View::TABLE);
}

std::shared_ptr<DemoPage> make_tree_table_page() {
  return make_component<TablePage>(View::TREE);
}

std::shared_ptr<DemoPage> make_cell_spans_page() {
  return make_component<TablePage>(View::LAYOUT);
}

}
