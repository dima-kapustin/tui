#pragma once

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

  // Writes text edited in place back to a node. The default is a no-op: a
  // model whose nodes are mutable overrides this and fires the ChangeEvent
  // that rebuilds the views.
  virtual void value_changed(std::shared_ptr<TreeNode> const &node, std::string text) {
  }
};

}
