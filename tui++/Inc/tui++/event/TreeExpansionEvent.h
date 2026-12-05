#pragma once

#include <memory>
#include <utility>

namespace tui {

class Tree;
class TreeNode;

struct TreeExpansionEvent {
  enum Id : unsigned {
    WILL_EXPAND,
    WILL_COLLAPSE,
    EXPANDED,
    COLLAPSED
  };

  const std::shared_ptr<Tree> source;
  const std::shared_ptr<TreeNode> node;
  const Id id;
  bool vetoed = false;  // only consulted on WILL_*

  constexpr TreeExpansionEvent(std::shared_ptr<Tree> source, std::shared_ptr<TreeNode> node, Id id) :
      source(std::move(source)), node(std::move(node)), id(id) {
  }
};

}
