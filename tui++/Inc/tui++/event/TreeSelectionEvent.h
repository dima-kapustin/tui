#pragma once

#include <memory>
#include <utility>

namespace tui {

class TreeSelectionModel;
class TreeNode;

struct TreeSelectionEvent {
  const std::shared_ptr<TreeSelectionModel> source;
  const std::shared_ptr<TreeNode> old_node;
  const std::shared_ptr<TreeNode> new_node;

  constexpr TreeSelectionEvent(std::shared_ptr<TreeSelectionModel> source, std::shared_ptr<TreeNode> old_node, std::shared_ptr<TreeNode> new_node) :
      source(std::move(source)), old_node(std::move(old_node)), new_node(std::move(new_node)) {
  }
};

}
