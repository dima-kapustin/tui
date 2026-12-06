#pragma once

#include <tui++/table/DefaultTreeTableNode.h>
#include <tui++/table/TreeTableModel.h>

#include <cstddef>
#include <memory>
#include <utility>

namespace tui {

class DefaultTreeTableModel: public TreeTableModel {
  std::shared_ptr<TreeNode> root;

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
  CellValue get_value(std::shared_ptr<TreeNode> const &node) const override {
    if (auto mutable_node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(node)) {
      return mutable_node->get_value();
    }
    return { };
  }

  CellValue get_value_at(std::shared_ptr<TreeNode> const &node, size_t column) const override {
    if (column == 0) {
      return get_value(node);
    }
    if (auto table_node = std::dynamic_pointer_cast<DefaultTreeTableNode>(node)) {
      return table_node->get_value(column);
    }
    return { };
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
      if (not mutable_node or mutable_node->get_value() == value) {
        return;
      }
      mutable_node->set_value(std::move(value));
      changed();
      return;
    }
    auto table_node = std::dynamic_pointer_cast<DefaultTreeTableNode>(node);
    if (not table_node or table_node->get_value(column) == value) {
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
};

}
