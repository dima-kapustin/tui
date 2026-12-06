#pragma once

#include <tui++/CellValue.h>
#include <tui++/tree/TreeNode.h>

#include <memory>
#include <utility>
#include <vector>

namespace tui {

class DefaultMutableTreeNode: public TreeNode, public std::enable_shared_from_this<DefaultMutableTreeNode> {
  CellValue value;
  std::weak_ptr<TreeNode> parent;
  std::vector<std::shared_ptr<TreeNode>> children;

  // A DefaultMutableTreeNode child gets its parent link set here; a custom
  // TreeNode manages its own.
  void adopt(std::shared_ptr<TreeNode> const &child) {
    if (auto node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(child)) {
      node->parent = shared_from_this();
    }
  }

public:
  explicit DefaultMutableTreeNode(CellValue value = {}) :
      value(std::move(value)) {
  }

  // A node is a shared tree member: a copy would duplicate the child vector
  // while the children still point at the original as their parent.
  DefaultMutableTreeNode(DefaultMutableTreeNode const &) = delete;
  DefaultMutableTreeNode &operator=(DefaultMutableTreeNode const &) = delete;

  CellValue const &get_value() const {
    return this->value;
  }

  void set_value(CellValue value) {
    this->value = std::move(value);
  }

  std::shared_ptr<TreeNode> get_parent() const override {
    return this->parent.lock();
  }

  size_t get_child_count() const override {
    return this->children.size();
  }

  std::shared_ptr<TreeNode> get_child(size_t index) const override {
    return index < get_child_count() ? this->children[index] : nullptr;
  }

  bool add(std::shared_ptr<TreeNode> child) {
    return insert(std::move(child), get_child_count());
  }

  bool insert(std::shared_ptr<TreeNode> child, size_t index) {
    // A node has one parent: a child still owned by another parent must be
    // removed there first. This also keeps a re-parenting insert from making
    // the parent chain disagree with the child lists.
    if (not child or child->get_parent()) {
      return false;
    }
    if (index > get_child_count()) {
      index = get_child_count();
    }
    // Inserting an ancestor under its own descendant would build a cycle and
    // make every model walk (the tree's row flattening included) loop.
    for (auto ancestor = std::shared_ptr<TreeNode>(shared_from_this()); ancestor; ancestor = ancestor->get_parent()) {
      if (ancestor == child) {
        return false;
      }
    }
    adopt(child);
    this->children.insert(this->children.begin() + index, std::move(child));
    return true;
  }

  void remove(size_t index) {
    if (index >= get_child_count()) {
      return;
    }
    if (auto node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(this->children[index])) {
      node->parent.reset();
    }
    this->children.erase(this->children.begin() + index);
  }

  void remove_all() {
    for (auto const &child : this->children) {
      if (auto node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(child)) {
        node->parent.reset();
      }
    }
    this->children.clear();
  }
};

inline std::shared_ptr<DefaultMutableTreeNode> make_tree_node(CellValue value) {
  return std::make_shared<DefaultMutableTreeNode>(std::move(value));
}

}
