#pragma once

#include <tui++/Object.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/EventSource.h>

#include <memory>

namespace tui {

class TreeNode;

class TreeModel: public Object, public EventSource<ChangeEvent>, public std::enable_shared_from_this<TreeModel> {
public:
  virtual ~TreeModel() = default;

  virtual std::shared_ptr<TreeNode> get_root() const = 0;
};

}
