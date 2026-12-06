#pragma once

#include <memory>
#include <utility>

namespace tui {

class Component;
class TreeNode;

struct TreeExpansionEvent {
  enum Id : unsigned {
    WILL_EXPAND,
    WILL_COLLAPSE,
    EXPANDED,
    COLLAPSED
  };

  // TreeTable fires the same event as Tree; both views are components.
  const std::shared_ptr<Component> source;
  const std::shared_ptr<TreeNode> node;
  const Id id;
  bool vetoed = false;  // only consulted on WILL_*

  constexpr TreeExpansionEvent(std::shared_ptr<Component> source, std::shared_ptr<TreeNode> node, Id id) :
      source(std::move(source)), node(std::move(node)), id(id) {
  }
};

}
