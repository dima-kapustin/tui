#pragma once

#include <tui++/tree/TreeNode.h>

#include <cstddef>
#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tui {

struct TreeRow {
  std::shared_ptr<TreeNode> node;
  size_t depth = 0;
};

struct TreeFlattening {
  std::vector<TreeRow> rows;
  std::unordered_set<TreeNode const *> reachable;
};

// Flattens `root`'s visible preorder rows and prunes `expanded` to the nodes
// the model still reaches.
//   - A node's children follow it only while the node is in `expanded`.
//   - A hidden root stays expanded and its row is dropped, so its children are
//     the top-level rows and every remaining depth drops by one.
//   - The pruning pass walks the whole model, so an expansion hidden under a
//     collapsed ancestor survives the rebuild.
//   - A visited set keeps a custom model with a cyclic parent/child relation
//     finite (the default node rejects such inserts).
// Shared by Tree and TreeTable: both keep expansion in the view and need the
// same hidden-node, hidden-root and cycle behavior.
inline TreeFlattening flatten_tree_rows(std::shared_ptr<TreeNode> const &root, std::unordered_set<TreeNode const *> &expanded, bool root_visible = true) {
  // The hidden root must stay open: collapsing it would leave the view blank.
  if (not root_visible and root) {
    expanded.insert(root.get());
  }
  auto result = TreeFlattening { };

  auto reachable = std::unordered_set<TreeNode const *> { };
  auto next_expanded = std::unordered_set<TreeNode const *> { };
  auto stack = std::vector<TreeRow> { };
  if (root) {
    stack.push_back( { root, 0 });
  }
  while (not stack.empty()) {
    auto entry = std::move(stack.back());
    stack.pop_back();
    if (not reachable.insert(entry.node.get()).second) {
      continue;
    }
    if (expanded.contains(entry.node.get())) {
      next_expanded.insert(entry.node.get());
    }
    for (auto index = entry.node->get_child_count(); index > 0; --index) {
      if (auto child = entry.node->get_child(index - 1)) {
        stack.push_back( { child, entry.depth + 1 });
      }
    }
  }
  expanded = std::move(next_expanded);
  result.reachable = std::move(reachable);

  auto rows = std::vector<TreeRow> { };
  auto visited = std::unordered_set<TreeNode const *> { };
  if (root) {
    stack.push_back( { root, 0 });
  }
  while (not stack.empty()) {
    auto entry = std::move(stack.back());
    stack.pop_back();
    if (not visited.insert(entry.node.get()).second) {
      continue;
    }
    rows.push_back(entry);
    if (expanded.contains(entry.node.get())) {
      for (auto index = entry.node->get_child_count(); index > 0; --index) {
        if (auto child = entry.node->get_child(index - 1)) {
          stack.push_back( { child, entry.depth + 1 });
        }
      }
    }
  }
  result.rows = std::move(rows);
  if (not root_visible and not result.rows.empty() and result.rows.front().node == root) {
    result.rows.erase(result.rows.begin());
    for (auto &row : result.rows) {
      --row.depth;
    }
  }
  return result;
}

}
