#pragma once

#include <tui++/CellValue.h>
#include <tui++/tree/DefaultMutableTreeNode.h>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace tui {

// A tree-table node: the DefaultMutableTreeNode value is column 0 and `values`
// holds the remaining columns. A missing value reads as empty.
class DefaultTreeTableNode: public DefaultMutableTreeNode {
  std::vector<CellValue> values;

public:
  using DefaultMutableTreeNode::get_value;
  using DefaultMutableTreeNode::set_value;

  explicit DefaultTreeTableNode(CellValue value = { }) :
      DefaultMutableTreeNode(std::move(value)) {
  }

  CellValue const *find_value(size_t column) const {
    if (column == 0) {
      return &DefaultMutableTreeNode::get_value();
    }
    return column - 1 < this->values.size() ? &this->values[column - 1] : nullptr;
  }

  CellValue get_value(size_t column) const {
    auto const *value = find_value(column);
    return value ? *value : CellValue { };
  }

  void set_value(size_t column, CellValue value) {
    if (column == 0) {
      DefaultMutableTreeNode::set_value(std::move(value));
      return;
    }
    if (column - 1 >= this->values.size()) {
      this->values.resize(column);
    }
    this->values[column - 1] = std::move(value);
  }
};

inline std::shared_ptr<DefaultTreeTableNode> make_tree_table_node(CellValue value) {
  return std::make_shared<DefaultTreeTableNode>(std::move(value));
}

}
