#pragma once

#include <tui++/tree/TreeModel.h>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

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

  // The value a node stores in one column, or null when the model has none.
  // The model owns the value; the pointer is valid until the model changes or
  // removes that value.
  virtual CellValue const *get_value_at(std::shared_ptr<TreeNode> const &node, size_t column) const = 0;

  // The value semantics of one displayed column. The default handles the
  // built-in CellValue types; a custom column overrides it with a CellFormat.
  virtual CellFormat const &get_column_format(size_t column) const {
    (void) column;
    return default_cell_format();
  }

  // The text the view shows for a value. The view is valid until the next text
  // fetch on the same view.
  virtual std::string_view get_text_at(std::shared_ptr<TreeNode> const &, size_t column, CellValue const &value, std::string &scratch) const {
    get_column_format(column).format_text(value, scratch);
    return scratch;
  }

  virtual CellValue value_from_text(std::shared_ptr<TreeNode> const &node, size_t column, std::string_view text) const {
    auto const *value = get_value_at(node, column);
    return get_column_format(column).get_value(text, value ? *value : empty_cell_value());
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
