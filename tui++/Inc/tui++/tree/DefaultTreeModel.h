#pragma once

#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/TreeModel.h>
#include <tui++/tree/TreeNode.h>

#include <memory>
#include <utility>

namespace tui {

class DefaultTreeModel: public TreeModel {
  std::shared_ptr<TreeNode> root;

public:
  explicit DefaultTreeModel(std::shared_ptr<TreeNode> root = {}) :
      root(std::move(root)) {
  }

  std::shared_ptr<TreeNode> get_root() const override {
    return this->root;
  }

  // The default node is mutable; every other TreeNode implementation keeps
  // its own storage and ignores the edit.
  void value_changed(std::shared_ptr<TreeNode> const &node, std::string text) override {
    auto mutable_node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(node);
    if (not mutable_node or mutable_node->get_text() == text) {
      return;
    }
    mutable_node->set_text(std::move(text));
    node_changed(node);
  }

  void set_root(std::shared_ptr<TreeNode> root) {
    if (this->root != root) {
      this->root = std::move(root);
      fire_event<ChangeEvent>(shared_from_this());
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
    fire_event<ChangeEvent>(shared_from_this());
  }

  void remove_node(std::shared_ptr<TreeNode> parent, size_t index) {
    auto node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(parent);
    if (not node or index >= node->get_child_count()) {
      return;
    }
    node->remove(index);
    fire_event<ChangeEvent>(shared_from_this());
  }

  void node_changed(std::shared_ptr<TreeNode> const &node) {
    fire_event<ChangeEvent>(shared_from_this());
  }
};

}
