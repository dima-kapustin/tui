#pragma once

#include <memory>

namespace tui {

class TextField;
class Tree;
class TreeNode;
class TreeCellEditorKeyForwarder;

// Edits one visible tree row in place: a text field laid over the row while
// the edited node stays in the model. The default editor uses one TextField
// and writes its text back through TreeModel::value_changed; a subclass
// overrides start_editing for a different field, stop_editing for a different
// commit path or update_bounds for a cell that is not at the text origin.
//
// The Tree owns the editor and is held weakly here: the field listeners and
// the Escape forwarder also capture the editor weakly, so an editor retained
// by a program after the tree is gone is inert rather than dangling.
class TreeCellEditor: public std::enable_shared_from_this<TreeCellEditor> {
public:
  TreeCellEditor();
  virtual ~TreeCellEditor();

  // An editor already in flight is cancelled first. A null node or one
  // without a visible row is rejected: only a row the tree paints can be
  // edited.
  virtual void start_editing(Tree &tree, std::shared_ptr<TreeNode> const &node);

  // Ends the edit: clears the editing state first (a focus-loss listener
  // fired by the teardown must not re-enter), hides and removes the field,
  // then commits the text through the model and gives the tree the focus
  // back.
  virtual void stop_editing(bool commit);

  // Ends the edit without taking the focus back: the focus-loss path, where
  // another component (a menu, a dialog) has already received it.
  virtual void stop_editing(bool commit, bool restore_focus);

  virtual bool is_editing() const;

  std::shared_ptr<TreeNode> get_node() const;

  // The tree being edited; empty before the first start_editing and after it
  // ends (or when the tree is gone).
  std::shared_ptr<Tree> get_tree() const;

  // The field the default editor creates on the first start_editing; null
  // until then.
  std::shared_ptr<TextField> get_text_field() const;

  // Repositions the field over the edited row; a row move, an expansion or a
  // backend switch changes the metrics.
  virtual void update_bounds();

private:
  std::weak_ptr<Tree> tree;
  std::shared_ptr<TreeNode> node;
  std::shared_ptr<TextField> field;
  std::shared_ptr<TreeCellEditorKeyForwarder> key_forwarder;
};

}
