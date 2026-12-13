#include <tui++/TreeTable.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TreeTableUI.h>

#include <tui++/table/DefaultTreeTableModel.h>
#include <tui++/table/TableCellEditor.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <algorithm>
#include <utility>

namespace tui {

namespace {

bool is_descendant_of(std::shared_ptr<TreeNode> const &node, std::shared_ptr<TreeNode> const &ancestor) {
  // A custom model can report a cyclic parent chain; a visited set keeps the
  // walk finite, the way flatten_tree_rows keeps its own walk finite.
  auto visited = std::unordered_set<TreeNode const *> { };
  for (auto parent = node ? node->get_parent() : nullptr; parent; parent = parent->get_parent()) {
    if (parent == ancestor) {
      return true;
    }
    if (not visited.insert(parent.get()).second) {
      return false;
    }
  }
  return false;
}

}

TreeTable::TreeTable() :
    tree_table_model(std::make_shared<DefaultTreeTableModel>()) {
  this->tree_table_model->add_listener(this->tree_model_listener);
}

void TreeTable::init() {
  base::init();
  // A tree table selects a whole row; the model still records the cell the
  // press landed on. This waits for init because set_row_selection_enabled
  // repaints, and a constructor runs before the component owns a shared_ptr.
  set_row_selection_enabled(true);
}

TreeTable::~TreeTable() {
  this->tree_table_model->remove_listener(this->tree_model_listener);
}

void TreeTable::set_tree_table_model(std::shared_ptr<TreeTableModel> model) {
  stop_editing(false);
  this->tree_table_model->remove_listener(this->tree_model_listener);
  if (model) {
    this->tree_table_model = std::move(model);
  } else {
    this->tree_table_model = std::make_shared<DefaultTreeTableModel>();
  }
  this->tree_table_model->add_listener(this->tree_model_listener);

  // The blocks anchor nodes of the model being replaced.
  this->subtree_spans.clear();
  this->expanded_nodes.clear();
  if (auto root = this->tree_table_model->get_root(); root and not root->is_leaf()) {
    this->expanded_nodes.insert(root.get());
  }

  rebuild_rows();
  // Rebuild before clearing: a selection listener must observe the new rows,
  // not the rows of the model being replaced.
  get_selection_model()->clear_selection();
  refresh_content_size();
  repaint();
}

std::shared_ptr<TreeTableModel> TreeTable::get_tree_table_model() const {
  return this->tree_table_model;
}

size_t TreeTable::get_row_count() const {
  return this->rows.size();
}

CellValue const &TreeTable::get_value_at(size_t row, size_t column) const {
  if (column < get_column_count()) {
    if (auto node = get_node_at_row(row)) {
      if (auto const *value = this->tree_table_model->get_value_at(node, get_model_column(column))) {
        return *value;
      }
    }
  }
  return empty_cell_value();
}

std::string_view TreeTable::get_text_at(size_t row, size_t column, CellValue const &value) const {
  if (column < get_column_count()) {
    if (auto node = get_node_at_row(row)) {
      return this->tree_table_model->get_text_at(node, get_model_column(column), value, this->text_scratch);
    }
  }
  return { };
}

bool TreeTable::is_cell_editable(size_t row, size_t column) const {
  auto node = get_node_at_row(row);
  return node != nullptr and column < get_column_count() and this->tree_table_model->is_cell_editable(node, get_model_column(column));
}

CellValue TreeTable::value_from_text(size_t row, size_t column, std::string_view text) const {
  if (column < get_column_count()) {
    if (auto node = get_node_at_row(row)) {
      return this->tree_table_model->value_from_text(node, get_model_column(column), text);
    }
  }
  return CellValue(text);
}

void TreeTable::value_changed(size_t row, size_t column, CellValue value) {
  if (column < get_column_count()) {
    if (auto node = get_node_at_row(row)) {
      this->tree_table_model->value_changed(node, get_model_column(column), std::move(value));
    }
  }
}

int TreeTable::get_cell_text_x(size_t row, size_t column) const {
  return column == get_tree_column() ? get_text_x(get_row_depth(row)) : Table::get_cell_text_x(row, column);
}

bool TreeTable::is_sortable() const {
  return false;
}

size_t TreeTable::get_tree_column() const {
  // A removed column can leave the stored index past the end; the tree falls
  // back to the last column until the program sets it explicitly.
  return get_column_count() > 0 ? std::min(this->tree_column, get_column_count() - 1) : 0;
}

void TreeTable::set_tree_column(size_t column) {
  column = get_column_count() > 0 ? std::min(column, get_column_count() - 1) : 0;
  if (this->tree_column == column) {
    return;
  }
  this->tree_column = column;
  if (is_editing()) {
    get_cell_editor()->update_bounds();
  }
  repaint();
}

size_t TreeTable::get_row_depth(size_t row) const {
  return row < this->rows.size() ? this->rows[row].depth : 0;
}

std::shared_ptr<TreeNode> TreeTable::get_node_at_row(size_t row) const {
  return row < this->rows.size() ? this->rows[row].node : nullptr;
}

int TreeTable::get_row_for_node(std::shared_ptr<TreeNode> const &node) const {
  if (not node) {
    return -1;
  }
  for (auto row = size_t { 0 }; row < this->rows.size(); ++row) {
    if (this->rows[row].node == node) {
      return int(row);
    }
  }
  return -1;
}

bool TreeTable::is_expanded(std::shared_ptr<TreeNode> const &node) const {
  return node and this->expanded_nodes.contains(node.get());
}

void TreeTable::set_expanded(std::shared_ptr<TreeNode> const &node, bool expanded) {
  if (not node or node->is_leaf() or is_expanded(node) == expanded) {
    return;
  }
  // The hidden root has no row to toggle and its children are the top level.
  if (not this->root_visible and node == this->tree_table_model->get_root()) {
    return;
  }

  auto source = shared_from_this();
  auto event = TreeExpansionEvent { source, node, //
      expanded ? TreeExpansionEvent::WILL_EXPAND : TreeExpansionEvent::WILL_COLLAPSE };
  fire_event(event);
  if (event.vetoed) {
    return;
  }

  auto row = get_row_for_node(node);
  auto old_height = get_preferred_size().height;

  auto selected = get_selection_model()->get_selected_cell();
  auto selected_node = selected ? get_node_at_row(selected->row) : nullptr;
  auto selected_column = selected ? selected->column : get_tree_column();
  // Only a collapse can hide the selected or edited node, and only when the
  // node is a descendant of the branch being closed.
  auto selection_hidden = not expanded and selected_node and is_descendant_of(selected_node, node);

  auto edited = is_editing() ? get_cell_editor()->get_cell() : std::nullopt;
  auto edited_node = edited ? get_node_at_row(edited->row) : nullptr;

  if (expanded) {
    this->expanded_nodes.insert(node.get());
  } else {
    this->expanded_nodes.erase(node.get());
  }
  rebuild_rows();
  refresh_content_size();

  // A selection is row-based here, so a hidden node cannot stay selected:
  // closing its branch lands on the closed branch's row.
  sync_rows(selected_node, selected_column, edited, edited_node, selection_hidden ? get_row_for_node(node) : -1);

  fire_event<TreeExpansionEvent>(source, node, //
      expanded ? TreeExpansionEvent::EXPANDED : TreeExpansionEvent::COLLAPSED);

  // Only the rows from the toggled one down can have moved; the content above
  // it is untouched, so the damage stays in a tail band. The preferred height
  // spans it whether rows were inserted or removed.
  if (row < 0) {
    return;
  }
  auto y = get_row_bounds(size_t(row)).y;
  auto height = std::max(old_height, get_preferred_size().height) - y;
  if (height > 0) {
    repaint(0, y, get_width(), height);
  }
}

void TreeTable::expand_row(size_t row) {
  if (row < this->rows.size()) {
    set_expanded(this->rows[row].node, true);
  }
}

void TreeTable::collapse_row(size_t row) {
  if (row < this->rows.size()) {
    set_expanded(this->rows[row].node, false);
  }
}

void TreeTable::set_subtree_span(std::shared_ptr<TreeNode> const &node, size_t column, HorizontalAlignment horizontal, VerticalAlignment vertical) {
  if (not node) {
    return;
  }
  auto found = std::ranges::find_if(this->subtree_spans, [&](SubtreeSpan const &span) {
    return span.node.lock() == node and span.column == column;
  });
  auto declared = SubtreeSpan { node, column, horizontal, vertical };
  if (found == this->subtree_spans.end()) {
    this->subtree_spans.push_back(std::move(declared));
  } else {
    *found = std::move(declared);
  }
  refresh_content_size();
  repaint();
}

void TreeTable::clear_subtree_spans() {
  if (this->subtree_spans.empty()) {
    return;
  }
  this->subtree_spans.clear();
  refresh_content_size();
  repaint();
}

size_t TreeTable::get_declared_span_count() const {
  return this->subtree_spans.size();
}

TableSpan TreeTable::get_declared_span_at(size_t index) const {
  if (index >= this->subtree_spans.size()) {
    return { };
  }
  auto const &declared = this->subtree_spans[index];
  auto row = get_row_for_node(declared.node.lock());
  if (row < 0) {
    return { };
  }
  return TableSpan { size_t(row), declared.column, get_visible_subtree_rows(size_t(row)), 1, declared.horizontal, declared.vertical };
}

size_t TreeTable::get_visible_subtree_rows(size_t row) const {
  if (row >= this->rows.size()) {
    return 1;
  }
  auto depth = this->rows[row].depth;
  auto end = row + 1;
  while (end < this->rows.size() and this->rows[end].depth > depth) {
    ++end;
  }
  return end - row;
}

int TreeTable::get_indent() const {
  return 2 * get_cell_width();
}

int TreeTable::get_text_x(size_t depth) const {
  return int(depth) * get_indent() + 2 * get_cell_width();
}

Rectangle TreeTable::get_handle_bounds(size_t row) const {
  if (row >= this->rows.size() or this->rows[row].node->is_leaf()) {
    return { };
  }
  return { get_column_x(get_tree_column()) + int(this->rows[row].depth) * get_indent(), //
           get_row_bounds(row).y, get_cell_width(), get_row_height() };
}

void TreeTable::rebuild_rows() {
  auto flattening = flatten_tree_rows(this->tree_table_model->get_root(), this->expanded_nodes, this->root_visible);
  this->rows = std::move(flattening.rows);
}

void TreeTable::set_root_visible(bool visible) {
  if (this->root_visible == visible) {
    return;
  }
  this->root_visible = visible;
  if (is_editing()) {
    stop_editing(false);
  }
  auto selected = get_selection_model()->get_selected_cell();
  auto selected_node = selected ? get_node_at_row(selected->row) : nullptr;
  auto selected_column = selected ? selected->column : get_tree_column();
  rebuild_rows();
  refresh_content_size();
  // Rows shift by one, and a selected root has no row: follow the node.
  sync_rows(selected_node, selected_column, std::nullopt, nullptr, -1);
  repaint();
}

void TreeTable::sync_rows(std::shared_ptr<TreeNode> const &selected_node, size_t selected_column, std::optional<TableCell> edited, std::shared_ptr<TreeNode> const &edited_node, int fallback_row) {
  if (is_editing()) {
    if (edited_node) {
      auto new_row = get_row_for_node(edited_node);
      if (new_row < 0) {
        stop_editing(false);
      } else if (size_t(new_row) != edited->row) {
        get_cell_editor()->move_to(size_t(new_row), edited->column);
      }
    } else {
      stop_editing(false);
    }
  }

  if (not selected_node) {
    return;
  }
  auto new_row = get_row_for_node(selected_node);
  if (new_row >= 0) {
    get_selection_model()->set_selected_cell(size_t(new_row), selected_column);
  } else if (fallback_row >= 0) {
    get_selection_model()->set_selected_cell(size_t(fallback_row), get_tree_column());
  } else {
    get_selection_model()->clear_selection();
  }
}

void TreeTable::toggle_row(size_t row) {
  if (row >= this->rows.size()) {
    return;
  }
  auto node = this->rows[row].node;
  if (not node->is_leaf()) {
    set_expanded(node, not is_expanded(node));
  }
}

bool TreeTable::handle_hit(int x, int y, size_t row) const {
  return get_handle_bounds(row).contains(x, y);
}

// ---- interaction ------------------------------------------------------------

void TreeTable::on_key_pressed(KeyEvent &e) {
  if (is_header_focused()) {
    Table::on_key_pressed(e);
    return;
  }

  auto selected = get_selection_model()->get_selected_cell();
  if (selected and selected->column == get_tree_column()) {
    auto node = get_node_at_row(selected->row);
    if (node) {
      switch (e.get_key_code()) {
      case KeyEvent::VK_LEFT:
        if (not node->is_leaf() and is_expanded(node)) {
          set_expanded(node, false);
          e.consume();
          return;
        }
        if (auto parent = node->get_parent()) {
          auto row = get_row_for_node(parent);
          if (row >= 0) {
            select_cell(size_t(row), get_tree_column());
            e.consume();
            return;
          }
        }
        break;
      case KeyEvent::VK_RIGHT:
        if (not node->is_leaf() and not is_expanded(node)) {
          set_expanded(node, true);
          e.consume();
          return;
        }
        break;
      default:
        break;
      }
    }
  }

  // A root or a leaf has no tree gesture of its own, and an expanded branch
  // leaves Right to the table: it moves to the next cell of the row. Both fall
  // through to the table's column movement.
  Table::on_key_pressed(e);
}

void TreeTable::on_mouse_pressed(MousePressEvent &e) {
  Table::on_mouse_pressed(e);
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  if (auto cell = get_cell_at(e.x, e.y); cell and cell->column == get_tree_column() and handle_hit(e.x, e.y, cell->row)) {
    toggle_row(cell->row);
    e.consume();
  }
}

void TreeTable::on_mouse_clicked(MouseClickEvent &e) {
  if (e.button == MouseEvent::LEFT_BUTTON and e.click_count >= 2) {
    if (auto cell = get_cell_at(e.x, e.y); cell and cell->column == get_tree_column()) {
      // A double click posts a second press as well, which toggles through the
      // handle; this click is what makes the net gesture one toggle even when
      // the pointer is on the handle.
      toggle_row(cell->row);
      e.consume();
      return;
    }
  }
  Table::on_mouse_clicked(e);
}

void TreeTable::model_changed(ChangeEvent &) {
  auto selected = get_selection_model()->get_selected_cell();
  auto selected_node = selected ? get_node_at_row(selected->row) : nullptr;
  auto selected_column = selected ? selected->column : get_tree_column();

  auto edited = is_editing() ? get_cell_editor()->get_cell() : std::nullopt;
  auto edited_node = edited ? get_node_at_row(edited->row) : nullptr;

  rebuild_rows();
  // The scroll range must cover the new rows before the selection/editor is
  // revealed again; the viewport clamps a scroll against its content size.
  refresh_content_size();

  // TreeTable rows carry node identity, so an insert above the edited node
  // keeps the edit on that node rather than cancelling it.
  sync_rows(selected_node, selected_column, edited, edited_node, -1);

  repaint();
}

void TreeTable::column_moved(size_t from, size_t to) {
  this->tree_column = mapped_column(this->tree_column, from, to);
}

void TreeTable::column_inserted(size_t index) {
  if (index <= this->tree_column) {
    ++this->tree_column;
  }
}

void TreeTable::column_removed(size_t index) {
  if (index < this->tree_column) {
    --this->tree_column;
  } else if (index == this->tree_column) {
    this->tree_column = get_column_count() > 0 ? std::min(index, get_column_count() - 1) : 0;
  }
}

std::optional<size_t> TreeTable::get_column_change_model_row(size_t row) const {
  // A column change reorders or resizes columns, never tree rows.
  return row < get_row_count() ? std::optional<size_t>(row) : std::nullopt;
}

void TreeTable::select_column_change_model_row(size_t model_row, size_t column) {
  if (model_row < get_row_count() and column < get_column_count()) {
    get_selection_model()->set_selected_cell(model_row, column);
  } else {
    get_selection_model()->clear_selection();
  }
}

std::string TreeTable::to_string() const {
  return describe("tree table");
}

std::shared_ptr<laf::ComponentUI> TreeTable::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
