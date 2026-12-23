// Exercises the TreeTable view: the flattened tree rows, expansion (including
// veto and selection remapping), node-identity editing across a model change,
// the tree-column gestures and the shared header reorder/focus.
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/TextField.h>
#include <tui++/TreeTable.h>
#include <tui++/Viewport.h>

#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTreeTableModel.h>
#include <tui++/table/DefaultTreeTableNode.h>
#include <tui++/table/TableCellEditor.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/TreeExpansionEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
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

static CellValue const &value_at(TreeTableModel const &model, std::shared_ptr<TreeNode> const &node, size_t column) {
  auto const *value = model.get_value_at(node, column);
  return value ? *value : empty_cell_value();
}

static std::string text_of(TreeModel const &model, std::shared_ptr<TreeNode> const &node) {
  auto scratch = std::string { };
  auto const *value = model.get_value(node);
  return std::string(model.get_text(node, value ? *value : empty_cell_value(), scratch));
}

static std::string text_at(TreeTableModel const &model, std::shared_ptr<TreeNode> const &node, size_t column) {
  auto scratch = std::string { };
  return std::string(model.get_text_at(node, column, value_at(model, node, column), scratch));
}

static std::string text_at(Table const &table, size_t row, size_t column) {
  return std::string(table.get_text_at(row, column, table.get_value_at(row, column)));
}

struct PaintedRowBackground {
  size_t row = 0;
  std::optional<Color> background;
};

// Records the graphics' background instead of drawing, so the row face the
// shared TableUI chose is observable without parsing the terminal stream.
class BackgroundRecorder: public TableCellRenderer {
public:
  mutable std::vector<PaintedRowBackground> rows;

  void paint_cell(Graphics &g, TableCellContext const &context) const override {
    this->rows.push_back(PaintedRowBackground { context.row, g.get_background_color() });
  }
};

static void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

static void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, modifiers);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
}

static void dispatch_press(std::shared_ptr<Table> const &table, int x, int y, MouseEvent::Button button = MouseEvent::LEFT_BUTTON) {
  auto event = MousePressEvent { table, MousePressEvent::MOUSE_PRESSED, button, to_modifiers(button), x, y, false };
  table->dispatch_event(event);
}

static void dispatch_click(std::shared_ptr<Table> const &table, int x, int y, unsigned click_count, MouseEvent::Button button = MouseEvent::LEFT_BUTTON) {
  auto event = MouseClickEvent { table, button, to_modifiers(button), x, y, click_count, false };
  table->dispatch_event(event);
}

void test_TreeTable() {
  terminal.set_type("text");

  auto root = make_tree_table_node("root");
  auto src = make_tree_table_node("src");
  auto main = make_tree_table_node("main.cpp");
  auto util = make_tree_table_node("util.cpp");
  auto docs = make_tree_table_node("docs");
  auto guide = make_tree_table_node("guide.md");
  root->set_value(1, "dir");
  src->set_value(1, "dir");
  docs->set_value(1, "dir");
  main->set_value(1, "cxx");
  main->set_value(2, int64_t { 4 });
  util->set_value(1, "cxx");
  util->set_value(2, int64_t { 2 });
  guide->set_value(1, "md");
  guide->set_value(2, int64_t { 1 });
  src->add(main);
  src->add(util);
  docs->add(guide);
  root->add(src);
  root->add(docs);

  auto model = std::make_shared<DefaultTreeTableModel>(root);
  auto changes = 0;
  model->add_listener([&changes](ChangeEvent &) {
    ++changes;
  });
  CHECK(model->get_root() == root);
  CHECK((value_at(*model, root, 0) == CellValue { "root" }));
  CHECK((value_at(*model, root, 1) == CellValue { "dir" }));
  CHECK((value_at(*model, main, 2) == CellValue { int64_t { 4 } }));
  CHECK(text_at(*model, main, 2) == "4");
  CHECK(model->is_cell_editable(main, 1));
  model->value_changed(src, 1, CellValue { "folder" });
  CHECK((src->get_value(1) == CellValue { "folder" }));
  CHECK(changes == 1);
  model->value_changed(src, 1, CellValue { "folder" });
  CHECK(changes == 1);
  src->set_value(1, "dir");

  // A plain DefaultMutableTreeNode still edits its column-0 text; only the
  // extra columns need the tree-table node.
  auto plain_root = make_tree_node("plain");
  auto plain_model = std::make_shared<DefaultTreeTableModel>(plain_root);
  CHECK(plain_model->is_cell_editable(plain_root, 0));
  CHECK(not plain_model->is_cell_editable(plain_root, 1));
  plain_model->value_changed(plain_root, 0, CellValue { "renamed" });
  CHECK((plain_root->get_value() == CellValue { "renamed" }));
  CHECK(text_of(*plain_model, plain_root) == "renamed");

  auto columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 16, { } },
      { "Type", 6, { } },
      { "Size", 4, { } },
  });

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto tree_table = make_component<TreeTable>();
  pane->set_viewport_view(tree_table);
  tree_table->set_column_model(columns);
  tree_table->set_tree_table_model(model);

  auto row_height = tree_table->get_row_height();
  auto cell = tree_table->get_cell_width();
  CHECK(cell >= 1);

  // ---- visible rows: the model expands its root on installation ----
  CHECK(tree_table->get_row_count() == 3); // root, src, docs
  CHECK(tree_table->get_node_at_row(0) == root);
  CHECK(tree_table->get_node_at_row(1) == src);
  CHECK(tree_table->get_node_at_row(2) == docs);
  CHECK(tree_table->get_row_depth(0) == 0);
  CHECK(tree_table->get_row_depth(1) == 1);
  CHECK(tree_table->get_row_depth(2) == 1);
  CHECK(tree_table->get_row_for_node(main) == -1);
  CHECK(tree_table->is_expanded(root));
  CHECK(not tree_table->is_expanded(src));
  CHECK(tree_table->get_tree_column() == 0);

  // ---- a hidden root's children are the top-level rows ----
  auto hidden_root = make_tree_table_node("root");
  auto hidden_first = make_tree_table_node("first");
  hidden_first->add(make_tree_table_node("first child"));
  hidden_root->add(hidden_first);
  hidden_root->add(make_tree_table_node("second"));
  auto hidden_table = make_component<TreeTable>();
  hidden_table->set_column_model(columns);
  hidden_table->set_tree_table_model(std::make_shared<DefaultTreeTableModel>(hidden_root));
  CHECK(hidden_table->is_root_visible());
  CHECK(hidden_table->get_row_count() == 3);
  hidden_table->set_root_visible(false);
  CHECK(not hidden_table->is_root_visible());
  CHECK(hidden_table->get_row_count() == 2);
  CHECK(hidden_table->get_node_at_row(0) == hidden_first);
  CHECK(hidden_table->get_row_depth(0) == 0);
  CHECK(hidden_table->get_row_for_node(hidden_root) == -1);

  // The hidden root stays expanded; a collapse cannot leave the tree blank.
  hidden_table->set_expanded(hidden_root, false);
  CHECK(hidden_table->is_expanded(hidden_root));
  CHECK(hidden_table->get_row_count() == 2);

  // A root selection has no row to show on, so hiding the root clears it.
  hidden_table->set_root_visible(true);
  CHECK(hidden_table->get_row_count() == 3);
  hidden_table->select_cell(0, 0);
  CHECK((hidden_table->get_selection_model()->get_selected_cell() == TableCell { 0, 0 }));
  hidden_table->set_root_visible(false);
  CHECK(not hidden_table->get_selection_model()->get_selected_cell());
  CHECK(hidden_table->get_row_count() == 2);

  // Cell values come from the node's columns, including the tree column.
  CHECK((tree_table->get_value_at(1, 0) == CellValue { "src" }));
  CHECK((tree_table->get_value_at(1, 1) == CellValue { "dir" }));
  CHECK(tree_table->get_value_at(1, 2).empty());
  CHECK(text_at(*tree_table, 1, 1) == "dir");
  CHECK(tree_table->get_cell_bounds(1, 0).y == tree_table->get_header_height() + row_height);
  CHECK(tree_table->get_column_width(0) == 16 * cell);
  CHECK(tree_table->get_column_width(1) == 6 * cell);

  // ---- expansion events and veto ----
  auto events = std::vector<TreeExpansionEvent::Id> { };
  auto veto = false;
  tree_table->add_listener([&](TreeExpansionEvent &e) {
    events.push_back(e.id);
    if (veto and e.id == TreeExpansionEvent::WILL_EXPAND) {
      e.vetoed = true;
    }
  });

  tree_table->set_expanded(src, true);
  CHECK(events.size() == 2);
  CHECK(events[0] == TreeExpansionEvent::WILL_EXPAND);
  CHECK(events[1] == TreeExpansionEvent::EXPANDED);
  CHECK(tree_table->get_row_count() == 5); // root, src, main, util, docs
  CHECK(tree_table->get_row_depth(2) == 2);
  CHECK((tree_table->get_value_at(2, 0) == CellValue { "main.cpp" }));
  CHECK((tree_table->get_value_at(2, 1) == CellValue { "cxx" }));
  CHECK((tree_table->get_value_at(2, 2) == CellValue { int64_t { 4 } }));
  CHECK(text_at(*tree_table, 2, 2) == "4");

  events.clear();
  veto = true;
  tree_table->set_expanded(docs, true);
  CHECK(events.size() == 1);
  CHECK(events[0] == TreeExpansionEvent::WILL_EXPAND);
  CHECK(not tree_table->is_expanded(docs));
  CHECK(tree_table->get_row_count() == 5);
  veto = false;

  // ---- a subtree span covers the visible descendants and follows expansion ----
  tree_table->set_subtree_span(src, 1, HorizontalAlignment::LEFT, VerticalAlignment::CENTER);
  auto subtree_row = size_t(tree_table->get_row_for_node(src));
  auto subtree_span = tree_table->get_cell_span(subtree_row, 1);
  CHECK(subtree_span.is_multi_cell());
  CHECK(subtree_span.rows == 3); // src, main and util; docs is a sibling
  CHECK(subtree_span.vertical == VerticalAlignment::CENTER);
  CHECK(tree_table->get_cell_bounds(subtree_row, 1).height == 3 * row_height);
  CHECK(tree_table->get_cell_bounds(subtree_row + 1, 1).empty());
  CHECK((tree_table->get_span_anchor(subtree_row + 2, 1) == TableCell { subtree_row, 1 }));
  tree_table->set_expanded(src, false);
  CHECK(not tree_table->get_cell_span(subtree_row, 1).is_multi_cell());
  tree_table->set_expanded(src, true);
  CHECK(tree_table->get_cell_span(subtree_row, 1).rows == 3);
  tree_table->clear_subtree_spans();
  CHECK(not tree_table->get_cell_span(subtree_row, 1).is_multi_cell());

  // ---- a collapse over the selection lands on the closed branch ----
  auto main_row = size_t(tree_table->get_row_for_node(main));
  tree_table->select_cell(main_row, 0);
  tree_table->set_expanded(src, false);
  CHECK(not tree_table->is_expanded(src));
  CHECK((tree_table->get_selection_model()->get_selected_cell() == TableCell { 1, 0 }));
  CHECK((tree_table->get_value_at(1, 0) == CellValue { "src" }));

  // ---- a model insertion keeps the selection on its node ----
  tree_table->set_expanded(src, true);
  main_row = size_t(tree_table->get_row_for_node(main));
  tree_table->select_cell(main_row, 0);
  auto before = make_tree_table_node("before");
  before->set_value(1, "dir");
  model->insert_node(root, before, 0);
  CHECK((tree_table->get_value_at(0, 0) == CellValue { "root" }));
  CHECK((tree_table->get_value_at(1, 0) == CellValue { "before" }));
  CHECK(tree_table->get_row_for_node(before) == 1);
  CHECK((tree_table->get_selection_model()->get_selected_cell() == TableCell { size_t(tree_table->get_row_for_node(main)), 0 }));
  model->remove_node(root, 0);

  // ---- keyboard: Left/Right are tree gestures on the tree column ----
  frame->set_visible(true);
  tree_table->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(tree_table->is_focus_owner());

  auto src_row = size_t(tree_table->get_row_for_node(src));
  tree_table->select_cell(src_row, 0);
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK(not tree_table->is_expanded(src));
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(tree_table->is_expanded(src));
  // An expanded branch leaves Right to the table: it moves to the next cell
  // of the row, not to the first child.
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK((tree_table->get_selection_model()->get_selected_cell() == TableCell { src_row, 1 }));
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK((tree_table->get_selection_model()->get_selected_cell() == TableCell { src_row, 0 }));

  // ---- mouse: the handle toggles, a double-click toggles the row ----
  tree_table->set_expanded(src, false);
  auto handle = tree_table->get_handle_bounds(src_row);
  CHECK(not handle.empty());
  dispatch_press(tree_table, handle.x + handle.width / 2, handle.y + handle.height / 2);
  CHECK(tree_table->is_expanded(src));

  tree_table->set_expanded(src, false);
  auto text_x = tree_table->get_column_x(0) + tree_table->get_text_x(1);
  auto src_y = tree_table->get_row_bounds(src_row).y + row_height / 2;
  dispatch_click(tree_table, text_x, src_y, 2);
  CHECK(tree_table->is_expanded(src));
  CHECK(not tree_table->is_editing());

  // ---- a live UI reinstall keeps the TreeTableUI override: keyboard and
  // handle gestures still toggle through the tree delegate ----
  laf::update_ui_tree(*tree_table);
  drain();
  CHECK(tree_table->is_focus_owner());
  tree_table->select_cell(src_row, 0);
  tree_table->set_expanded(src, true);
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK(not tree_table->is_expanded(src));
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(tree_table->is_expanded(src));
  tree_table->set_expanded(src, false);
  dispatch_press(tree_table, handle.x + handle.width / 2, handle.y + handle.height / 2);
  CHECK(tree_table->is_expanded(src));

  // ---- editing the tree column and an extra column ----
  tree_table->select_cell(main_row, 0);
  tree_table->start_editing();
  CHECK(tree_table->is_editing());
  auto editor = tree_table->get_cell_editor();
  auto field = editor->get_text_field();
  CHECK(field);
  field->set_text("main.cxx");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not tree_table->is_editing());
  CHECK((main->get_value() == CellValue { "main.cxx" }));
  CHECK((tree_table->get_value_at(main_row, 0) == CellValue { "main.cxx" }));

  auto type_row = size_t(tree_table->get_row_for_node(main));
  tree_table->select_cell(type_row, 1);
  tree_table->start_editing();
  field->set_text("hxx");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK((main->get_value(1) == CellValue { "hxx" }));
  CHECK((tree_table->get_value_at(type_row, 1) == CellValue { "hxx" }));

  // A typed size cell displays its number, keeps it when the edit parses and
  // turns to text when it does not.
  tree_table->select_cell(type_row, 2);
  tree_table->start_editing();
  CHECK(field->get_text() == "4");
  field->set_text("42");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK((main->get_value(2) == CellValue { int64_t { 42 } }));
  CHECK(text_at(*tree_table, type_row, 2) == "42");
  tree_table->start_editing();
  field->set_text("big");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK((main->get_value(2) == CellValue { "big" }));
  CHECK(text_at(*tree_table, type_row, 2) == "big");
  tree_table->value_changed(type_row, 2, CellValue { int64_t { 4 } });
  CHECK((main->get_value(2) == CellValue { int64_t { 4 } }));

  // The tree column's editor covers the whole cell and insets its text after
  // the indentation, so the edit starts at the painted text origin.
  auto edit_row = size_t(tree_table->get_row_for_node(main));
  auto cell_bounds = tree_table->get_cell_bounds(edit_row, 0);
  CHECK(cell_bounds.x == tree_table->get_column_x(0));
  CHECK(cell_bounds.y == tree_table->get_row_bounds(edit_row).y);
  CHECK(tree_table->get_cell_text_x(edit_row, 0) == tree_table->get_text_x(2));

  // ---- an insertion above the edited node moves the edit with the node ----
  tree_table->select_cell(edit_row, 0);
  tree_table->start_editing();
  CHECK(tree_table->is_editing());
  auto edit_margin = field->get_client_property<Insets>("TextField.Margin");
  CHECK((edit_margin and edit_margin->left == tree_table->get_text_x(2)));
  CHECK(field->get_x() == cell_bounds.x);
  CHECK(field->get_width() == cell_bounds.width - tree_table->get_cell_width());
  auto before_edit = make_tree_table_node("before-edit");
  laf::update_ui_tree(*tree_table);
  drain();
  CHECK(tree_table->is_editing());
  model->insert_node(root, before_edit, 0);
  CHECK(tree_table->is_editing());
  CHECK((editor->get_cell() == TableCell { size_t(tree_table->get_row_for_node(main)), 0 }));
  CHECK((main->get_value() == CellValue { "main.cxx" }));
  tree_table->stop_editing(false);
  model->remove_node(root, 0);

  // ---- the header focuses and reorders; sorting is disabled ----
  auto src_type_row = size_t(tree_table->get_row_for_node(src));
  tree_table->select_cell(src_type_row, 0);
  tree_table->focus_header(0);
  CHECK(tree_table->is_header_focused());
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not tree_table->get_sort_key());
  // Moving the tree column carries its tree-column index with it; the
  // focused header column follows the moved column.
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(columns->get_column(0).title == "Type");
  CHECK(columns->get_column(1).title == "Name");
  CHECK(tree_table->get_tree_column() == 1);
  CHECK(tree_table->get_header_focused_column() == 1);
  CHECK((tree_table->get_selection_model()->get_selected_cell() == TableCell { src_type_row, 1 }));
  // The tree descriptors moved with their data: display 0 is Type and the
  // tree column at display 1 still reads the node model column 0.
  CHECK((tree_table->get_value_at(src_type_row, 0) == CellValue { "dir" }));
  CHECK((tree_table->get_value_at(src_type_row, 1) == CellValue { "src" }));
  CHECK(tree_table->get_cell_text_x(src_type_row, 1) == tree_table->get_text_x(1));
  CHECK(tree_table->get_cell_text_x(src_type_row, 0) == tree_table->get_cell_padding());
  dispatch_key(frame, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN);
  CHECK(columns->get_column(0).title == "Name");
  CHECK(tree_table->get_tree_column() == 0);
  CHECK(tree_table->get_header_focused_column() == 0);
  CHECK((tree_table->get_selection_model()->get_selected_cell() == TableCell { src_type_row, 0 }));
  CHECK((tree_table->get_value_at(src_type_row, 0) == CellValue { "src" }));
  tree_table->focus_body();

  // ---- the delegate paints the hierarchy, the titles and the extra values ----
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  tree_table->set_expanded(src, true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  std::cout.rdbuf(old_cout);

  auto emitted = capture.str();
  auto glyph = [](Char const &c) {
    return std::string { std::string_view(c) };
  };
  for (auto text : { "Name", "Type", "root", "src", "main.cxx", "hxx", "docs" }) {
    CHECK(emitted.find(text) != std::string::npos);
  }
  CHECK(emitted.find(glyph(Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK)) != std::string::npos);
  CHECK(emitted.find(glyph(Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK)) != std::string::npos);
  CHECK(emitted.find(glyph(Symbols::VERTICAL_LIGHT)) != std::string::npos or
      emitted.find(glyph(Symbols::T_LEFT_LIGHT)) != std::string::npos or
      emitted.find(glyph(Symbols::UP_AND_RIGHT_LIGHT)) != std::string::npos);

  // ---- auto width includes the tree indentation ----
  auto tree_cell = tree_table->get_cell_width();
  auto tree_row = size_t(tree_table->get_row_for_node(main));
  auto text = text_at(*tree_table, tree_row, 0);
  columns->set_column_auto_width(0, true);
  // The deepest cell's indent plus its text, two padding cells and the
  // separator cell the auto width reserves.
  CHECK(tree_table->get_column_width(0) == (int(text.size()) + tree_table->get_text_x(2) + 2) * tree_cell);

  // ---- a narrow wrapped tree column grows its rows ----
  columns->set_column_max_width(0, 6);
  CHECK(tree_table->get_column_width(0) == (6 + 2 + 1) * tree_cell);
  columns->set_column_wrap(0, true);
  CHECK(tree_table->get_row_height(tree_row) > tree_table->get_row_height());
  CHECK(tree_table->get_row_bounds(tree_row).height == tree_table->get_row_height(tree_row));

  // ---- a tall wrapped tree cell spans its guides; the handle stays on the
  // first line ----
  auto long_branch = make_tree_table_node("branch");
  long_branch->add(make_tree_table_node("child"));
  model->insert_node(src, long_branch, 0);
  auto long_row = size_t(tree_table->get_row_for_node(long_branch));
  auto long_bounds = tree_table->get_row_bounds(long_row);
  CHECK(long_bounds.height > tree_table->get_row_height());
  auto long_handle = tree_table->get_handle_bounds(long_row);
  CHECK(not long_handle.empty());
  CHECK(long_handle.y == long_bounds.y);
  CHECK(long_handle.height == tree_table->get_row_height());

  auto wrap_capture = std::ostringstream { };
  auto *wrap_old_cout = std::cout.rdbuf(wrap_capture.rdbuf());
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  std::cout.rdbuf(wrap_old_cout);

  // The tall cell's ancestor column carries one vertical glyph per line.
  auto wrap_emitted = wrap_capture.str();
  auto vertical = glyph(Symbols::VERTICAL_LIGHT);
  auto verticals = size_t { 0 };
  for (auto at = wrap_emitted.find(vertical); at != std::string::npos; at = wrap_emitted.find(vertical, at + vertical.size())) {
    ++verticals;
  }
  CHECK(verticals >= size_t(long_bounds.height));

  // ---- moving the selection off a subtree block clears the whole block ----
  frame->set_visible(false);
  auto block_root = make_tree_table_node("root");
  auto block_branch = make_tree_table_node("branch");
  block_branch->add(make_tree_table_node("one"));
  block_branch->add(make_tree_table_node("two"));
  block_root->add(block_branch);
  block_root->add(make_tree_table_node("tail"));
  auto block_frame = make_component<Frame>();
  block_frame->set_size(screen.get_size());
  auto block_pane = make_component<ScrollPane>();
  block_frame->add(block_pane);
  auto block_table = make_component<TreeTable>();
  block_pane->set_viewport_view(block_table);
  block_table->set_column_model(columns);
  block_table->set_tree_table_model(std::make_shared<DefaultTreeTableModel>(block_root));
  block_table->set_expanded(block_branch, true);
  block_table->set_subtree_span(block_branch, 1, HorizontalAlignment::LEFT, VerticalAlignment::CENTER);
  block_frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();

  auto block_row = size_t(block_table->get_row_for_node(block_branch));
  auto block = block_table->get_cell_span(block_row, 1);
  CHECK(block.rows > 1);
  block_table->select_cell(block_row, 0);
  screen.repaint_damaged();

  auto stale_capture = std::ostringstream { };
  auto *stale_old_cout = std::cout.rdbuf(stale_capture.rdbuf());
  block_table->select_cell(size_t(block_table->get_row_for_node(block_root)), 0);
  screen.repaint_damaged();
  std::cout.rdbuf(stale_old_cout);

  // The block's bottom row is damaged and emitted: only the anchor's row band
  // was repainted before, leaving that row in the old selection color.
  auto last_row = block_row + block.rows - 1;
  auto last_point = convert_point_to_screen(0, block_table->get_row_y(last_row), block_table);
  auto cup = "\x1b[" + std::to_string(last_point.y + 1) + ";";
  CHECK(stale_capture.str().find(cup) != std::string::npos);
  block_table->clear_subtree_spans();
  block_frame->set_visible(false);

  // ---- the shared row face reaches the tree table's tree column too ----
  auto stripe_root = make_tree_table_node("root");
  stripe_root->add(make_tree_table_node("child"));
  stripe_root->add(make_tree_table_node("other"));
  auto stripe_model = std::make_shared<DefaultTreeTableModel>(stripe_root);
  auto stripe_renderer = std::make_shared<BackgroundRecorder>();
  auto stripe_table = make_component<TreeTable>();
  auto stripe_background = Color { 10, 20, 30 };
  auto stripe_alternate = Color { 40, 50, 60 };
  stripe_table->set_tree_table_model(stripe_model);
  stripe_table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> { { "A", 4, { } } }));
  stripe_table->set_tree_column(0);
  stripe_table->set_expanded(stripe_root, true);
  stripe_table->set_cell_renderer(stripe_renderer);
  stripe_table->set_background_color(stripe_background);
  stripe_table->set_client_property("Table.AlternateRowBackgroundColor", std::optional<Color> { stripe_alternate });
  auto stripe_frame = make_component<Frame>();
  stripe_frame->set_size(Dimension { 20, 6 });
  auto stripe_pane = make_component<ScrollPane>();
  stripe_frame->add(stripe_pane);
  stripe_pane->set_viewport_view(stripe_table);
  stripe_frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  CHECK(not stripe_renderer->rows.empty());
  for (auto const &row : stripe_renderer->rows) {
    auto expected = row.row % 2 == 1 ? stripe_alternate : stripe_background;
    CHECK(row.background == std::optional<Color> { expected });
  }
  stripe_frame->set_visible(false);
}
