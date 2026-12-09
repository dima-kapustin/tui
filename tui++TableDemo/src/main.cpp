// Table demo for tui++.
//
// A standalone executable that exercises the Table and TreeTable components --
// their models, column models, per-column cell renderers, sorting, header
// focus and reordering, the in-place editor and the Scrollable contract that
// lets a ScrollPane scroll them -- with either rendering backend:
//
//     TableDemo               text screen (cell-based escape sequences)
//     TableDemo text          same as the default
//     TableDemo sixel         sixel screen (pixel-based graphics)
//     TableDemo --log-events  ... with the event/resize/graphics log on
//
// The window shows a 24-row file table, an 18-node project tree table or a
// four-row layout table in a shared ScrollPane, with a one-line status panel
// under it that follows the selected cell, the sort key, the header focus, the
// tree expansion state and the backend. View > Table/Tree table/Layout table
// swaps the pane's viewport view; View > Row selection paints whole rows and
// marks the focused cell inside the band; Columns > Proportional Width gives
// the first and last columns weights (the middle columns stay fixed), so
// Wider/Narrower moves the ratio instead of a fixed width; Rows > Proportional
// Height lets the layout table's two middle rows share its spare height while
// the header and footer keep their fixed lines. The layout table also merges
// the Body section over its two rows (centered both ways) and the Footer's
// Rule and Note cells (right-aligned), so a merged cell paints as one block.
// Restore Original Order clears the sort; View > Grid toggles the vertical
// grid lines through the Table.ShowVerticalLines client property. The Size
// column is right-aligned by the demo's renderer and the Type column paints
// its text in a type-dependent color.
//
// Keys: arrows move the selection, Up from the first row focuses the header,
// Left/Right move the focused header column, Ctrl+Left/Right reorder it,
// Enter/Space sorts, Down/Escape returns to the body. F2 or Enter starts
// editing; Enter commits, Escape cancels. In the tree table, Right expands a
// collapsed branch, or moves to the next cell when the branch is open; Left
// collapses a branch or returns to the parent. Mouse: a click selects a cell,
// a header click sorts (repeated clicks flip the direction, then restore the
// original order), a double-click edits (or toggles a tree row), the wheel
// scrolls. File > Exit quits (Ctrl+C too); the Look and Feel menu switches the
// backend live.

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CellFormat.h>
#include <tui++/CellValue.h>
#include <tui++/Char.h>
#include <tui++/CheckBox.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/Color.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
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
// header focus and the sort key change inside the protected interaction hooks
// and fire no event of their own, so the demo refreshes after the base class
// has handled the gesture.
class DemoTable final: public Table {
public:
  std::function<void()> interaction;

protected:
  void on_key_pressed(KeyEvent &e) override {
    Table::on_key_pressed(e);
    notify();
  }

  void on_mouse_pressed(MousePressEvent &e) override {
    Table::on_mouse_pressed(e);
    notify();
  }

  void on_mouse_clicked(MouseClickEvent &e) override {
    Table::on_mouse_clicked(e);
    notify();
  }

private:
  void notify() {
    if (this->interaction) {
      this->interaction();
    }
  }
};

class DemoTreeTable final: public TreeTable {
public:
  std::function<void()> interaction;

protected:
  void on_key_pressed(KeyEvent &e) override {
    TreeTable::on_key_pressed(e);
    notify();
  }

  void on_mouse_pressed(MousePressEvent &e) override {
    TreeTable::on_mouse_pressed(e);
    notify();
  }

  void on_mouse_clicked(MouseClickEvent &e) override {
    TreeTable::on_mouse_clicked(e);
    notify();
  }

private:
  void notify() {
    if (this->interaction) {
      this->interaction();
    }
  }
};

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
  std::shared_ptr<ButtonGroup> laf_group;  // the Look and Feel menu's radio group
  std::shared_ptr<ButtonGroup> view_group; // the View menu's radio group
  std::shared_ptr<CheckBoxMenuItem> grid;  // the View menu's grid toggle
  // The View menu's row-selection toggle, the Columns menu's width toggle and
  // the Rows menu's height toggle for the layout table.
  std::shared_ptr<CheckBoxMenuItem> row_selection;
  std::shared_ptr<CheckBoxMenuItem> proportional;
  std::shared_ptr<CheckBoxMenuItem> rows_proportional;
  std::string backend;
  View view = View::TABLE;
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
  auto view_name = state.view == View::TREE ? "tree table" : state.view == View::LAYOUT ? "layout table" : "table";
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
      text += "  sort: " + table->get_column_model()->get_column(key->column).title + (key->ascending ? " asc" : " desc");
    } else {
      text += "  sort: none";
    }
  } else {
    text += "  sort: n/a";
  }

  if (table->is_header_focused()) {
    text += "  header: " + table->get_column_model()->get_column(table->get_header_focused_column()).title;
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

// Swaps the single ScrollPane's viewport view; the widgets stay alive in the
// state and keep their own selection, expansion and column widths.
void switch_view(DemoState &state, View view) {
  if (state.view == view) {
    active_table(state)->request_focus(FocusEvent::Cause::ACTIVATION);
    state.status->refresh();
    return;
  }
  active_table(state)->stop_editing(true);
  state.view = view;
  auto table = active_table(state);
  state.pane->set_viewport_view(table);
  table->request_focus(FocusEvent::Cause::ACTIVATION);
  state.status->refresh();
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
  auto enabled = state.proportional and state.proportional->is_selected();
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
  auto enabled = state.rows_proportional and state.rows_proportional->is_selected();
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
  auto visible = state.grid and state.grid->is_selected();
  for (auto &&table : { std::static_pointer_cast<Table>(state.table), std::static_pointer_cast<Table>(state.tree_table), std::static_pointer_cast<Table>(state.layout_table) }) {
    table->set_client_property("Table.ShowVerticalLines", visible);
    table->repaint();
  }
  state.status->refresh();
}

// View > Row selection: one band per row instead of one face per cell; the
// cell under the cursor keeps a brighter shade of the band.
void apply_row_selection(DemoState &state) {
  auto enabled = state.row_selection and state.row_selection->is_selected();
  for (auto &&table : { std::static_pointer_cast<Table>(state.table), std::static_pointer_cast<Table>(state.tree_table), std::static_pointer_cast<Table>(state.layout_table) }) {
    table->set_row_selection_enabled(enabled);
    table->repaint();
  }
  state.status->refresh();
}

// The frame and the pieces the switch loop refreshes.
struct TableDemo {
  std::shared_ptr<Frame> frame;
  std::shared_ptr<DemoState> state;
};

// An item whose pick closes its popup and then runs `action`.
std::shared_ptr<MenuItem> add_item(const std::shared_ptr<Menu> &menu, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<MenuItem>(std::move(text), Char { mnemonic }) : make_component<MenuItem>(std::move(text));
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

// A radio row: its pick joins the item's group, closes the popup and runs the
// action. The group keeps the radio items mutually exclusive.
std::shared_ptr<RadioButtonMenuItem> add_radio_item(const std::shared_ptr<Menu> &menu, const std::shared_ptr<ButtonGroup> &group, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<RadioButtonMenuItem>(std::move(text), Char { mnemonic }) : make_component<RadioButtonMenuItem>(std::move(text));
  group->add(item);
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

// A check box row: the model toggles before the ActionEvent fires, so the
// action observes the new state.
std::shared_ptr<CheckBoxMenuItem> add_check_item(const std::shared_ptr<Menu> &menu, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<CheckBoxMenuItem>(std::move(text), Char { mnemonic }) : make_component<CheckBoxMenuItem>(std::move(text));
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

// A click on a top-level menu opens its popup (closing every other menu's).
// A press on the menu whose popup is already open closes it immediately; the
// release must remember the press state because the menu's own release
// handling closes an open popup through the selection manager, which would
// otherwise make this wiring reopen it.
void wire_menu_popup_toggle(const std::shared_ptr<Menu> &menu, const std::initializer_list<std::shared_ptr<Menu>> &others) {
  auto weak_self = std::weak_ptr<Menu> { menu };
  auto weak_others = std::vector<std::weak_ptr<Menu>> { };
  weak_others.reserve(others.size());
  for (auto &&other : others) {
    weak_others.emplace_back(other);
  }
  auto open_at_press = std::make_shared<bool>(false);
  menu->add_listener([weak_self, weak_others, open_at_press](MousePressEvent &e) {
    auto self = weak_self.lock();
    if (not self) {
      return;
    }
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      *open_at_press = self->is_popup_menu_visible();
      if (*open_at_press) {
        self->set_popup_menu_visible(false);
        self->set_armed(true);
        self->repaint();
        e.consume();
      }
      return;
    }
    if (e.id != MousePressEvent::MOUSE_RELEASED) {
      return;
    }
    if (*open_at_press) {
      *open_at_press = false;
      e.consume();
      return;
    }
    if (not self->is_popup_menu_visible()) {
      for (auto &&weak_other : weak_others) {
        if (auto other = weak_other.lock()) {
          other->set_popup_menu_visible(false);
        }
      }
      self->set_popup_menu_visible(true);
    }
    self->set_armed(true);
    self->repaint();
    e.consume();
  });
}

TableDemo build_table_demo(std::string_view backend, std::shared_ptr<std::string> requested_backend) {
  auto state = std::make_shared<DemoState>();
  state->backend = backend;

  // ---- the Table view: 24 files, six columns ---------------------------
  auto table = make_component<DemoTable>();
  state->table = table;
  table->set_name("file table");
  auto table_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "CMakeLists.txt", "script", 2048, Date { 2026, 11, 2 }, false, "done" },
      { "build.sh", "script", 3072, Date { 2026, 11, 2 }, true, "open" },
      { "README.md", "docs", 12288, Date { 2026, 11, 4 }, true, "done" },
      { "Table.h", "header", 9216, Date { 2026, 12, 1 }, false, "busy" },
      { "TreeTable.h", "header", 5120, Date { 2026, 12, 1 }, false, "open" },
      { "Table.cpp", "source", 38912, Date { 2026, 12, 3 }, true, "busy" },
      { "TreeTable.cpp", "source", 14336, Date { 2026, 12, 3 }, true, "open" },
      { "TableColumnModel.h", "header", 3072, Date { 2026, 11, 28 }, false, "done" },
      { "DefaultTableModel.h", "header", 4096, Date { 2026, 11, 28 }, false, "paused" },
      { "DefaultTreeTableModel.h", "header", 4096, Date { 2026, 11, 30 }, false, "done" },
      { "DefaultTreeTableNode.h", "header", 2048, Date { 2026, 11, 30 }, true, "open" },
      { "TableCellRenderer.cpp", "source", 6144, Date { 2026, 11, 26 }, false, "done" },
      { "TableCellEditor.cpp", "source", 8192, Date { 2026, 11, 26 }, true, "busy" },
      { "TableUI.h", "header", 7168, Date { 2026, 12, 2 }, false, "paused" },
      { "TreeTableUI.h", "header", 3072, Date { 2026, 12, 2 }, true, "open" },
      { "test_Table.cpp", "test", 26624, Date { 2026, 12, 4 }, true, "busy" },
      { "test_TreeTable.cpp", "test", 22528, Date { 2026, 12, 4 }, false, "done" },
      { "test_TableUI.cpp", "test", 15360, Date { 2026, 12, 4 }, true, "paused" },
      { "guide.md", "docs", 11264, Date { 2026, 10, 19 }, false, "done" },
      { "layout.md", "docs", 8192, Date { 2026, 10, 21 }, false, "open" },
      { "look_and_feel.md", "docs", 9216, Date { 2026, 10, 25 }, true, "done" },
      { "scroll_pane.cpp", "source", 12288, Date { 2026, 11, 9 }, false, "busy" },
      { "menu.cpp", "source", 17408, Date { 2026, 11, 12 }, true, "paused" },
      { "theme.cpp", "source", 10240, Date { 2026, 11, 16 }, false, "open" },
  });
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
  // A repeated header gesture also reaches the model's original order.
  table->set_sort_cycle_including_original_order(true);

  // ---- the TreeTable view: an 18-node project hierarchy ----------------
  auto tree_table = make_component<DemoTreeTable>();
  state->tree_table = tree_table;
  tree_table->set_name("project tree table");
  auto type_editor = std::make_shared<ComboBoxCellEditor>(std::vector<ComboBoxCellEditor::Item> {
      { "dir", "dir" },
      { "source", "source" },
      { "header", "header" },
      { "test", "test" },
      { "docs", "docs" },
      { "script", "script" },
      { "data", "data" },
      { "tool", "tool" },
  });
  tree_table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      TableColumn { "Name", 24, { } },
      TableColumn { "Type", 9, std::make_shared<TypeCellRenderer>(), TableColumn::UNASSIGNED_MODEL_COLUMN, type_editor },
      TableColumn { "Size", 8, std::make_shared<SizeCellRenderer>() },
  }));
  auto project = make_project_table();
  tree_table->set_tree_table_model(std::make_shared<DefaultTreeTableModel>(project.root));
  tree_table->set_tree_column(0);
  // The root opens as part of set_tree_table_model; open one branch on top.
  tree_table->set_expanded(project.src, true);

  // ---- the Layout view: fixed rows and rows that share the spare height --
  auto layout_table = make_component<Table>();
  state->layout_table = layout_table;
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
  // The Body section spans its two weighted rows; the Footer's Rule and Note
  // merge under one right-aligned cell.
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

  auto frame = make_component<Frame>();
  frame->set_background_color(Color { 14, 16, 24 });
  frame->set_size(screen.get_size());
  frame->set_name("table demo frame");

  auto pane = make_component<ScrollPane>();
  state->pane = pane;
  pane->set_name("table scroll pane");
  pane->set_background_color(Color { 10, 12, 18 });
  pane->set_viewport_view(table);
  frame->add(pane, BorderLayout::CENTER);

  auto status = make_component<StatusLine>();
  state->status = status;
  status->set_background_color(Color { 8, 10, 15 });
  status->set_foreground_color(Color { 130, 140, 160 });
  status->set_name("status line");
  apply_metric_sizes(*state);
  frame->add(status, BorderLayout::SOUTH);

  // The status owns the lambda and the state owns the status; a strong state
  // capture would close that loop and keep the whole demo alive.
  status->text = [weak_state = std::weak_ptr<DemoState> { state }] {
    auto state = weak_state.lock();
    return state ? status_text(*state) : std::string { };
  };
  // Selection, focus, model edits, tree expansion and the gestures that
  // change the sort key or the header focus all refresh the status text.
  for (auto &&view : { std::static_pointer_cast<Table>(table), std::static_pointer_cast<Table>(tree_table), std::static_pointer_cast<Table>(layout_table) }) {
    view->get_selection_model()->add_listener([status](TableSelectionEvent &) {
      status->refresh();
    });
    // Losing the focus clears the header focus, so the status line follows
    // the focus change too.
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
  status->refresh();

  // ---- the menu bar -----------------------------------------------------
  auto weak_state = std::weak_ptr<DemoState> { state };

  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  add_item(file_menu, "Exit", 'X', [] {
    terminal.shutdown();
  });

  auto edit_menu = make_component<Menu>("Edit");
  edit_menu->set_mnemonic('E');
  add_item(edit_menu, "Rename", 'R', [weak_state] {
    if (auto state = weak_state.lock()) {
      active_table(*state)->start_editing();
    }
  });

  auto view_menu = make_component<Menu>("View");
  view_menu->set_mnemonic('V');
  auto view_group = std::make_shared<ButtonGroup>();
  state->view_group = view_group;
  auto view_table = add_radio_item(view_menu, view_group, "Table", 0, [weak_state] {
    if (auto state = weak_state.lock()) {
      switch_view(*state, View::TABLE);
    }
  });
  add_radio_item(view_menu, view_group, "Tree table", 0, [weak_state] {
    if (auto state = weak_state.lock()) {
      switch_view(*state, View::TREE);
    }
  });
  add_radio_item(view_menu, view_group, "Layout table", 0, [weak_state] {
    if (auto state = weak_state.lock()) {
      switch_view(*state, View::LAYOUT);
    }
  });
  view_table->set_selected(true);
  view_menu->add_separator();
  state->grid = add_check_item(view_menu, "Grid", 'G', [weak_state] {
    if (auto state = weak_state.lock()) {
      apply_grid(*state);
    }
  });
  state->grid->set_selected(true);
  state->row_selection = add_check_item(view_menu, "Row selection", 'R', [weak_state] {
    if (auto state = weak_state.lock()) {
      apply_row_selection(*state);
    }
  });
  state->row_selection->set_selected(true);
  apply_row_selection(*state);

  auto columns_menu = make_component<Menu>("Columns");
  columns_menu->set_mnemonic('C');
  add_item(columns_menu, "Wider", 'W', [weak_state] {
    if (auto state = weak_state.lock()) {
      adjust_column_width(*state, 2);
    }
  });
  add_item(columns_menu, "Narrower", 'N', [weak_state] {
    if (auto state = weak_state.lock()) {
      adjust_column_width(*state, -2);
    }
  });
  state->proportional = add_check_item(columns_menu, "Proportional Width", 'P', [weak_state] {
    if (auto state = weak_state.lock()) {
      apply_proportional_column_width(*state);
    }
  });
  apply_proportional_column_width(*state);
  columns_menu->add_separator();
  // The explicit undo for a sorted table, independent of the header's cycle.
  add_item(columns_menu, "Restore Original Order", 'O', [weak_state] {
    if (auto state = weak_state.lock()) {
      active_table(*state)->clear_sort();
      state->status->refresh();
    }
  });

  auto rows_menu = make_component<Menu>("Rows");
  rows_menu->set_mnemonic('R');
  state->rows_proportional = add_check_item(rows_menu, "Proportional Height", 'P', [weak_state] {
    if (auto state = weak_state.lock()) {
      apply_proportional_row_height(*state);
    }
  });
  state->rows_proportional->set_selected(true);
  apply_proportional_row_height(*state);

  auto laf_menu = laf::create_look_and_feel_menu(backend, [requested_backend](std::string next) {
    *requested_backend = std::move(next);
    terminal.shutdown();
  });
  state->laf_group = laf_menu.group;

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(edit_menu);
  menu_bar->add(view_menu);
  menu_bar->add(columns_menu);
  menu_bar->add(rows_menu);
  menu_bar->add(laf_menu.menu);
  frame->set_menu_bar(menu_bar);
  menu_bar->set_name("menu bar");
  wire_menu_popup_toggle(file_menu, { edit_menu, view_menu, columns_menu, rows_menu, laf_menu.menu });
  wire_menu_popup_toggle(edit_menu, { file_menu, view_menu, columns_menu, rows_menu, laf_menu.menu });
  wire_menu_popup_toggle(view_menu, { file_menu, edit_menu, columns_menu, rows_menu, laf_menu.menu });
  wire_menu_popup_toggle(columns_menu, { file_menu, edit_menu, view_menu, rows_menu, laf_menu.menu });
  wire_menu_popup_toggle(rows_menu, { file_menu, edit_menu, view_menu, columns_menu, laf_menu.menu });
  wire_menu_popup_toggle(laf_menu.menu, { file_menu, edit_menu, view_menu, columns_menu, rows_menu });

  // A click on either view dismisses an open menu; the view still gets the
  // click for its selection, header and editing gestures.
  auto dismiss_menus = [file_menu, edit_menu, view_menu, columns_menu, rows_menu, laf_menu_menu = laf_menu.menu](MousePressEvent &e) {
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    for (auto &&menu : { file_menu, edit_menu, view_menu, columns_menu, rows_menu, laf_menu_menu }) {
      if (menu->is_popup_menu_visible()) {
        menu->set_popup_menu_visible(false);
      }
    }
  };
  table->add_listener(dismiss_menus);
  tree_table->add_listener(dismiss_menus);
  layout_table->add_listener(dismiss_menus);

  frame->set_visible(true);
  table->request_focus(FocusEvent::Cause::ACTIVATION);
  table->select_cell(0, 0);
  tree_table->select_cell(0, 0);
  status->refresh();
  return { frame, state };
}

int usage(const char *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "Table demo for tui++. A 24-row file table, an 18-node project\n"
               "tree table and a four-row layout table share one ScrollPane, with\n"
               "a status line that follows the selection, sort key, header focus\n"
               "and expansion state:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "\n"
               "Keys: arrows move, Up from the first row focuses the header,\n"
               "Left/Right move the focused header column, Ctrl+Left/Right reorder\n"
               "it, Enter/Space sorts, Down/Escape returns. F2 or Edit > Rename\n"
               "starts editing; Enter commits; Escape cancels. TreeTable: Right\n"
               "expands a collapsed branch or moves to the next cell, Left\n"
               "collapses or returns, Enter toggles. Mouse: click selects or sorts,\n"
               "double-click edits or toggles. View switches the table, the layout\n"
               "view, row selection and the grid; Columns resizes and toggles\n"
               "proportional widths, Rows toggles the layout table's proportional\n"
               "heights; the layout table's Body and Footer cells merge over rows\n"
               "and columns; File > Exit quits; Look and Feel switches the backend.\n",
               program);
  return 1;
}

} // namespace

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      type = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << type << ')');
  }

  terminal.set_type(type);
  auto requested_backend = std::make_shared<std::string>();
  auto demo = build_table_demo(type, requested_backend);

  for (;;) {
    terminal.set_title("tui++ Table demo - " + type);
    terminal.run_event_loop();
    if (requested_backend->empty()) {
      break;
    }
    type = *requested_backend;
    requested_backend->clear();
    terminal.set_type(type);
    demo.state->backend = type;
    laf::update_ui_tree(*demo.frame);
    apply_metric_sizes(*demo.state);
    laf::reattach_frame(demo.frame);
    active_table(*demo.state)->request_focus(FocusEvent::Cause::ACTIVATION);
    demo.state->status->refresh();
  }
}
