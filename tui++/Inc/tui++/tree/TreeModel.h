#pragma once

#include <tui++/CellValue.h>
#include <tui++/Object.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/EventSource.h>

#include <memory>
#include <string>

namespace tui {

class TreeNode;

class TreeModel: public Object, public EventSource<ChangeEvent>, public std::enable_shared_from_this<TreeModel> {
public:
  virtual ~TreeModel() = default;

  virtual std::shared_ptr<TreeNode> get_root() const = 0;

  // The value a node stores, which a tree shows in its one column.
  virtual CellValue get_value(std::shared_ptr<TreeNode> const &node) const = 0;

  // The text the view shows for a node's value. The default formats the
  // value; a model with its own display text overrides it.
  virtual std::string get_text(std::shared_ptr<TreeNode> const &node) const {
    return format_cell_value(get_value(node));
  }

  // The value an in-place edit produces. The default keeps the node's
  // alternative when the text parses as that type.
  virtual CellValue value_from_text(std::shared_ptr<TreeNode> const &node, std::string text) const {
    return parse_cell_value(text, get_value(node));
  }

  // Writes an edited value back to a node. The default is a no-op: a model
  // whose nodes are mutable overrides this and fires the ChangeEvent that
  // rebuilds the views.
  virtual void value_changed(std::shared_ptr<TreeNode> const &node, CellValue value) {
    (void) node;
    (void) value;
  }
};

}
