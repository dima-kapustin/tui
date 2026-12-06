#pragma once

#include <tui++/CellFormat.h>
#include <tui++/CellValue.h>
#include <tui++/Object.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/EventSource.h>

#include <memory>
#include <string>
#include <string_view>

namespace tui {

class TreeNode;

class TreeModel: public Object, public EventSource<ChangeEvent>, public std::enable_shared_from_this<TreeModel> {
public:
  virtual ~TreeModel() = default;

  virtual std::shared_ptr<TreeNode> get_root() const = 0;

  // The value a node stores, which a tree shows in its one column; null when
  // the model has none. The model owns the value; the pointer is valid until
  // the model changes or removes that value.
  virtual CellValue const *get_value(std::shared_ptr<TreeNode> const &node) const = 0;

  // The value semantics of the tree's one column. The default handles the
  // built-in CellValue types; a custom type overrides it with a CellFormat.
  virtual CellFormat const &get_cell_format() const {
    return default_cell_format();
  }

  // The text the view shows for a node's value. The default formats the value
  // into the caller's `scratch` and returns a view of it; a model with its own
  // display text returns a view of its own string and leaves the buffer alone.
  // The view is valid until the next text fetch on the same view.
  virtual std::string_view get_text(std::shared_ptr<TreeNode> const &, CellValue const &value, std::string &scratch) const {
    get_cell_format().format_text(value, scratch);
    return scratch;
  }

  // The value an in-place edit produces. The default keeps the node's
  // type when the text parses as that type.
  virtual CellValue value_from_text(std::shared_ptr<TreeNode> const &node, std::string_view text) const {
    auto const *value = get_value(node);
    return get_cell_format().get_value(text, value ? *value : empty_cell_value());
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
