#pragma once

#include <cstddef>
#include <memory>

namespace tui {

// The tree's structure: a parent link and children. A node's value belongs to
// its model, which decides where it stores it.
class TreeNode {
public:
  virtual ~TreeNode() = default;

  virtual std::shared_ptr<TreeNode> get_parent() const = 0;
  virtual size_t get_child_count() const = 0;
  virtual std::shared_ptr<TreeNode> get_child(size_t index) const = 0;

  virtual bool is_leaf() const {
    return get_child_count() == 0;
  }
};

}
