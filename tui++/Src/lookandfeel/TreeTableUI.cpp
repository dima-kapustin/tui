#include <tui++/lookandfeel/TreeTableUI.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

namespace tui::laf {

namespace {

void toggle_row(TreeTable &table, size_t row) {
  if (row >= table.get_row_count()) {
    return;
  }
  auto node = table.get_node_at_row(row);
  if (node and not node->is_leaf()) {
    table.set_expanded(node, not table.is_expanded(node));
  }
}

}

void TreeTableUI::key_pressed(KeyEvent &e) {
  if (not this->table) {
    return;
  }
  auto &table = static_cast<TreeTable &>(*this->table);
  if (table.is_header_focused() or table.is_editing()) {
    TableUI::key_pressed(e);
    return;
  }

  auto selected = table.get_selection_model()->get_selected_cell();
  if (selected and selected->column == table.get_tree_column()) {
    auto node = table.get_node_at_row(selected->row);
    if (node) {
      switch (e.get_key_code()) {
      case KeyEvent::VK_LEFT:
        if (not node->is_leaf() and table.is_expanded(node)) {
          table.set_expanded(node, false);
          e.consume();
          return;
        }
        if (auto parent = node->get_parent()) {
          auto row = table.get_row_for_node(parent);
          if (row >= 0) {
            table.select_cell(size_t(row), table.get_tree_column());
            e.consume();
            return;
          }
        }
        break;
      case KeyEvent::VK_RIGHT:
        if (not node->is_leaf() and not table.is_expanded(node)) {
          table.set_expanded(node, true);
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
  TableUI::key_pressed(e);
}

void TreeTableUI::mouse_pressed(MousePressEvent &e) {
  if (not this->table) {
    return;
  }
  auto &table = static_cast<TreeTable &>(*this->table);
  TableUI::mouse_pressed(e);
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  if (auto cell = table.get_cell_at(e.x, e.y); cell and cell->column == table.get_tree_column() and table.get_handle_bounds(cell->row).contains(e.x, e.y)) {
    toggle_row(table, cell->row);
    e.consume();
  }
}

void TreeTableUI::mouse_clicked(MouseClickEvent &e) {
  if (not this->table) {
    return;
  }
  auto &table = static_cast<TreeTable &>(*this->table);
  if (e.button == MouseEvent::LEFT_BUTTON and e.click_count >= 2) {
    if (auto cell = table.get_cell_at(e.x, e.y); cell and cell->column == table.get_tree_column()) {
      // A double click posts a second press as well, which toggles through the
      // handle; this click is what makes the net gesture one toggle even when
      // the pointer is on the handle.
      toggle_row(table, cell->row);
      e.consume();
      return;
    }
  }
  TableUI::mouse_clicked(e);
}

}
