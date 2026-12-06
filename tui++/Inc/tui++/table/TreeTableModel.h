#pragma once

#include <tui++/tree/TreeModel.h>

#include <cstddef>
#include <memory>
#include <string>

namespace tui {

class TreeNode;

// SwingX's TreeTableModel: the node hierarchy supplies one value per
// displayed column. Column titles, widths and order stay in the table's
// column model; column 0 is the node's value in DefaultTreeTableModel.
class TreeTableModel: public TreeModel {
public:
  virtual ~TreeTableModel() = default;

  // A Tree drives the node-level hooks through this model too.
  using TreeModel::value_changed;
  using TreeModel::value_from_text;

  virtual CellValue get_value_at(std::shared_ptr<TreeNode> const &node, size_t column) const = 0;

  virtual std::string get_text_at(std::shared_ptr<TreeNode> const &node, size_t column) const {
    return format_cell_value(get_value_at(node, column));
  }

  virtual CellValue value_from_text(std::shared_ptr<TreeNode> const &node, size_t column, std::string text) const {
    return parse_cell_value(text, get_value_at(node, column));
  }

  virtual bool is_cell_editable(std::shared_ptr<TreeNode> const &node, size_t column) const {
    (void) node;
    (void) column;
    return false;
  }

  // Writes an edited value back to one node column. The default is a no-op: a
  // read-only model ignores the edit; a mutable model overrides this and fires
  // the ChangeEvent that rebuilds the views.
  virtual void value_changed(std::shared_ptr<TreeNode> const &node, size_t column, CellValue value) {
    (void) node;
    (void) column;
    (void) value;
  }
};

}
