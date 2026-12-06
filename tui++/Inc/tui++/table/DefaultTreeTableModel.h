#pragma once

#include <tui++/table/DefaultTreeTableNode.h>
#include <tui++/table/TreeTableModel.h>

#include <cstddef>
#include <deque>
#include <memory>
#include <utility>
#include <vector>

namespace tui {

class DefaultTreeTableModel: public TreeTableModel {
  std::shared_ptr<TreeNode> root;
  // A deque keeps refs to existing formats valid when a later column is set.
  std::deque<CellFormat> formats;

  void changed() {
    fire_event<ChangeEvent>(shared_from_this());
  }

public:
  explicit DefaultTreeTableModel(std::shared_ptr<TreeNode> root = { }) :
      root(std::move(root)) {
  }

  std::shared_ptr<TreeNode> get_root() const override {
    return this->root;
  }

  // TreeModel's one-value hook is column 0.
  CellValue const *get_value(std::shared_ptr<TreeNode> const &node) const override {
    return find_value(node, 0);
  }

  CellValue const *get_value_at(std::shared_ptr<TreeNode> const &node, size_t column) const override {
    return find_value(node, column);
  }

  CellFormat const &get_column_format(size_t column) const override {
    return column < this->formats.size() ? this->formats[column] : default_cell_format();
  }

  // The tree's one-column hooks read column 0.
  CellFormat const &get_cell_format() const override {
    return get_column_format(0);
  }

  // A format changes the text, parsing and order of a column, so the views
  // rebuild as they would for a value change.
  void set_column_format(size_t column, CellFormat format) {
    if (column >= this->formats.size()) {
      this->formats.resize(column + 1);
    }
    this->formats[column] = std::move(format);
    changed();
  }

  bool is_cell_editable(std::shared_ptr<TreeNode> const &node, size_t column) const override {
    if (not node) {
      return false;
    }
    // Column 0 is the node's value, which a plain DefaultMutableTreeNode also
    // stores; only the extra columns need the tree-table node.
    if (column == 0) {
      return std::dynamic_pointer_cast<DefaultMutableTreeNode>(node) != nullptr;
    }
    return std::dynamic_pointer_cast<DefaultTreeTableNode>(node) != nullptr;
  }

  // The two-argument form of TreeModel writes the node's value (column 0).
  void value_changed(std::shared_ptr<TreeNode> const &node, CellValue value) override {
    value_changed(node, 0, std::move(value));
  }

  void value_changed(std::shared_ptr<TreeNode> const &node, size_t column, CellValue value) override {
    if (column == 0) {
      auto mutable_node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(node);
      if (not mutable_node or get_column_format(0).is_equal(mutable_node->get_value(), value)) {
        return;
      }
      mutable_node->set_value(std::move(value));
      changed();
      return;
    }
    auto table_node = std::dynamic_pointer_cast<DefaultTreeTableNode>(node);
    if (not table_node or get_column_format(column).is_equal(table_node->get_value(column), value)) {
      return;
    }
    table_node->set_value(column, std::move(value));
    changed();
  }

  void set_root(std::shared_ptr<TreeNode> root) {
    if (this->root != root) {
      this->root = std::move(root);
      changed();
    }
  }

  void insert_node(std::shared_ptr<TreeNode> parent, std::shared_ptr<TreeNode> child, size_t index) {
    auto node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(parent);
    if (not node or not child) {
      return;
    }
    if (not node->insert(std::move(child), index)) {
      return;
    }
    changed();
  }

  void remove_node(std::shared_ptr<TreeNode> parent, size_t index) {
    auto node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(parent);
    if (not node or index >= node->get_child_count()) {
      return;
    }
    node->remove(index);
    changed();
  }

  void node_changed(std::shared_ptr<TreeNode> const &) {
    changed();
  }

private:
  CellValue const *find_value(std::shared_ptr<TreeNode> const &node, size_t column) const {
    if (column == 0) {
      if (auto mutable_node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(node)) {
        return &mutable_node->get_value();
      }
      return nullptr;
    }
    if (auto table_node = std::dynamic_pointer_cast<DefaultTreeTableNode>(node)) {
      return table_node->find_value(column);
    }
    return nullptr;
  }
};

}
