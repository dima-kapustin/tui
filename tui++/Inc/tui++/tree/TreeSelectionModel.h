#pragma once

#include <tui++/Object.h>
#include <tui++/tree/TreeNode.h>

#include <tui++/event/EventSource.h>
#include <tui++/event/TreeSelectionEvent.h>

#include <memory>
#include <utility>

namespace tui {

class TreeSelectionModel: public Object, public EventSource<TreeSelectionEvent>, public std::enable_shared_from_this<TreeSelectionModel> {
  std::shared_ptr<TreeNode> selected_node;

public:
  std::shared_ptr<TreeNode> get_selected_node() const {
    return this->selected_node;
  }

  void set_selected_node(std::shared_ptr<TreeNode> node) {
    if (this->selected_node != node) {
      auto old_node = std::exchange(this->selected_node, std::move(node));
      fire_event<TreeSelectionEvent>(std::static_pointer_cast<TreeSelectionModel>(shared_from_this()), old_node, this->selected_node);
    }
  }

  void clear_selection() {
    set_selected_node(nullptr);
  }

  bool is_selected() const {
    return this->selected_node != nullptr;
  }
};

}
