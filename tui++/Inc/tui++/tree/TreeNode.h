#pragma once

#include <cstddef>
#include <memory>
#include <string>

namespace tui {

class TreeNode {
public:
  virtual ~TreeNode() = default;

  virtual std::string const &get_text() const = 0;
  virtual std::shared_ptr<TreeNode> get_parent() const = 0;
  virtual size_t get_child_count() const = 0;
  virtual std::shared_ptr<TreeNode> get_child(size_t index) const = 0;

  virtual bool is_leaf() const {
    return get_child_count() == 0;
  }
};

}
