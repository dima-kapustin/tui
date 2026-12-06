// Exercises the tree data layer: DefaultMutableTreeNode's child and parent
// links, and the ChangeEvent / TreeSelectionEvent sources the views listen to.
#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/DefaultTreeModel.h>
#include <tui++/tree/TreeModel.h>
#include <tui++/tree/TreeSelectionModel.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/TreeSelectionEvent.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

using namespace tui;

namespace {

// A structure-only TreeNode: the value belongs to the model, so this node
// stores nothing. The default model has no way to write into a node that is
// not a DefaultMutableTreeNode.
class ImmutableTreeNode final: public TreeNode {
public:
  std::shared_ptr<TreeNode> get_parent() const override {
    return { };
  }

  size_t get_child_count() const override {
    return 0;
  }

  std::shared_ptr<TreeNode> get_child(size_t) const override {
    return { };
  }
};

// Supplies the value ImmutableTreeNode does not store, while keeping
// TreeModel's default no-op value_changed.
class ImmutableValueModel final: public TreeModel {
  std::shared_ptr<TreeNode> root;
  CellValue value;

public:
  ImmutableValueModel(std::shared_ptr<TreeNode> root, CellValue value) :
      root(std::move(root)), value(std::move(value)) {
  }

  std::shared_ptr<TreeNode> get_root() const override {
    return this->root;
  }

  CellValue const *get_value(std::shared_ptr<TreeNode> const &node) const override {
    return node == this->root ? &this->value : nullptr;
  }
};

}

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

static CellValue const &value_of(TreeModel const &model, std::shared_ptr<TreeNode> const &node) {
  auto const *value = model.get_value(node);
  return value ? *value : empty_cell_value();
}

static std::string text_of(TreeModel const &model, std::shared_ptr<TreeNode> const &node) {
  auto scratch = std::string { };
  return std::string(model.get_text(node, value_of(model, node), scratch));
}

void test_TreeModel() {
  // ---- DefaultMutableTreeNode: value, children and order ----
  auto plain = std::make_shared<DefaultMutableTreeNode>();
  CHECK(plain->get_value().empty());
  CHECK(plain->get_child_count() == 0);
  CHECK(plain->is_leaf());
  CHECK(not plain->get_parent());

  auto root = make_tree_node("root");
  CHECK((root->get_value() == CellValue { "root" }));

  auto a = make_tree_node("a");
  auto b = make_tree_node("b");
  auto c = make_tree_node("c");
  root->add(a);
  root->add(c);
  root->insert(b, 1);
  CHECK(root->get_child_count() == 3);
  CHECK(root->get_child(0) == a);
  CHECK(root->get_child(1) == b);
  CHECK(root->get_child(2) == c);
  CHECK(not root->is_leaf());

  // insert clamps past the end and ignores a null child.
  auto d = make_tree_node("d");
  root->insert(d, 99);
  CHECK(root->get_child(3) == d);
  root->insert(nullptr, 0);
  CHECK(root->get_child_count() == 4);

  CHECK(not root->get_child(4));

  // Parent links come from the node the child was added to.
  CHECK(a->get_parent() == root);
  CHECK(b->get_parent() == root);
  CHECK(d->get_parent() == root);
  CHECK(not root->get_parent());

  // remove clears the removed child's parent; out of range is a no-op.
  root->remove(1);
  CHECK(root->get_child_count() == 3);
  CHECK(not b->get_parent());
  CHECK(root->get_child(1) == c);
  root->remove(99);
  CHECK(root->get_child_count() == 3);

  root->remove_all();
  CHECK(root->get_child_count() == 0);
  CHECK(root->is_leaf());
  CHECK(not a->get_parent());
  CHECK(not d->get_parent());

  // ---- DefaultTreeModel: every mutation fires one ChangeEvent ----
  auto next = make_tree_node("next");
  auto model = std::make_shared<DefaultTreeModel>(next);
  auto changes = 0;
  model->add_listener([&changes](ChangeEvent &) {
    ++changes;
  });
  CHECK(model->get_root() == next);

  auto other = make_tree_node("other");
  model->set_root(other);
  CHECK(model->get_root() == other);
  CHECK(changes == 1);

  model->set_root(other);  // the same root fires nothing
  CHECK(changes == 1);

  model->insert_node(other, a, 0);
  CHECK(other->get_child_count() == 1);
  CHECK(other->get_child(0) == a);
  CHECK(other->get_child(0)->get_parent() == other);
  CHECK(changes == 2);

  model->insert_node(nullptr, a, 0);  // a null parent is a no-op
  CHECK(changes == 2);
  model->insert_node(other, nullptr, 0);  // a null child is a no-op
  CHECK(changes == 2);

  model->remove_node(other, 0);
  CHECK(other->get_child_count() == 0);
  CHECK(not a->get_parent());
  CHECK(changes == 3);

  model->remove_node(other, 99);  // out of range is a no-op
  CHECK(changes == 3);

  // Inserting an ancestor under its descendant would create a cycle; the
  // insert is rejected and nothing fires.
  other->add(a);
  a->add(other);
  CHECK(a->get_child_count() == 0);
  CHECK(other->get_parent().get() == nullptr);

  model->node_changed(other);
  CHECK(changes == 4);

  // ---- value_changed: a mutable node's value, exactly one ChangeEvent ----
  auto renaming_root = make_tree_node("before");
  auto renaming_model = std::make_shared<DefaultTreeModel>(renaming_root);
  auto rename_changes = 0;
  renaming_model->add_listener([&rename_changes](ChangeEvent &) {
    ++rename_changes;
  });

  renaming_model->value_changed(renaming_root, CellValue { "after" });
  CHECK((renaming_root->get_value() == CellValue { "after" }));
  CHECK((value_of(*renaming_model, renaming_model->get_root()) == CellValue { "after" }));
  CHECK(text_of(*renaming_model, renaming_root) == "after");
  CHECK(rename_changes == 1);

  renaming_model->value_changed(renaming_root, CellValue { "after" }); // the same value fires nothing
  CHECK(rename_changes == 1);

  // A node outside the default node type has no storage the model can write
  // into; its own model supplies the value and keeps it.
  auto custom_node = std::make_shared<ImmutableTreeNode>();
  auto custom_model = std::make_shared<ImmutableValueModel>(custom_node, CellValue { "custom" });
  renaming_model->value_changed(custom_node, CellValue { "ignored" });
  CHECK(rename_changes == 1);
  CHECK((value_of(*custom_model, custom_node) == CellValue { "custom" }));

  auto custom_changes = 0;
  custom_model->add_listener([&custom_changes](ChangeEvent &) {
    ++custom_changes;
  });
  custom_model->value_changed(custom_node, CellValue { "ignored" });
  CHECK((value_of(*custom_model, custom_node) == CellValue { "custom" }));
  CHECK(custom_changes == 0);

  renaming_model->value_changed(nullptr, CellValue { "ignored" });
  CHECK(rename_changes == 1);

  // ---- typed values: formatting, edit coercion and equality suppression ----
  auto typed_root = make_tree_node(int64_t { 7 });
  auto typed_model = std::make_shared<DefaultTreeModel>(typed_root);
  CHECK((value_of(*typed_model, typed_root) == CellValue { int64_t { 7 } }));
  CHECK(text_of(*typed_model, typed_root) == "7");
  CHECK((typed_model->value_from_text(typed_root, "42") == CellValue { int64_t { 42 } }));
  CHECK((typed_model->value_from_text(typed_root, "many") == CellValue { "many" }));

  auto typed_changes = 0;
  typed_model->add_listener([&typed_changes](ChangeEvent &) {
    ++typed_changes;
  });
  typed_model->value_changed(typed_root, CellValue { int64_t { 7 } });
  CHECK(typed_changes == 0);
  typed_model->value_changed(typed_root, CellValue { int64_t { 42 } });
  CHECK(typed_changes == 1);
  CHECK((typed_root->get_value() == CellValue { int64_t { 42 } }));
  CHECK(text_of(*typed_model, typed_root) == "42");

  // A rejected insert through the model fires nothing: a child that still has
  // a parent is not re-parented implicitly, and an ancestor cannot go under
  // its own descendant.
  auto guarded_root = make_tree_node("guarded");
  auto guarded_child = make_tree_node("guarded child");
  guarded_root->add(guarded_child);
  auto guarded_model = std::make_shared<DefaultTreeModel>(guarded_root);
  auto guarded_changes = 0;
  guarded_model->add_listener([&guarded_changes](ChangeEvent &) {
    ++guarded_changes;
  });
  auto other_parent = make_tree_node("other parent");
  CHECK(not other_parent->add(guarded_child));
  guarded_model->insert_node(other_parent, guarded_child, 0);
  CHECK(guarded_child->get_parent() == guarded_root);
  CHECK(other_parent->get_child_count() == 0);
  CHECK(guarded_changes == 0);

  guarded_model->insert_node(guarded_child, guarded_root, 0);
  CHECK(guarded_root->get_parent().get() == nullptr);
  CHECK(guarded_child->get_child_count() == 0);
  CHECK(guarded_changes == 0);

  // ---- TreeSelectionModel: old and new node travel with the event ----
  auto selection = std::make_shared<TreeSelectionModel>();
  auto selection_changes = 0;
  std::shared_ptr<TreeNode> old_node;
  std::shared_ptr<TreeNode> new_node;
  selection->add_listener([&](TreeSelectionEvent &e) {
    ++selection_changes;
    CHECK(e.source == selection);
    old_node = e.old_node;
    new_node = e.new_node;
  });
  CHECK(not selection->is_selected());
  CHECK(not selection->get_selected_node());

  selection->set_selected_node(other);
  CHECK(selection->is_selected());
  CHECK(selection->get_selected_node() == other);
  CHECK(selection_changes == 1);
  CHECK(not old_node);
  CHECK(new_node == other);

  selection->set_selected_node(other);  // the same node fires nothing
  CHECK(selection_changes == 1);

  selection->set_selected_node(a);
  CHECK(selection_changes == 2);
  CHECK(old_node == other);
  CHECK(new_node == a);

  selection->clear_selection();
  CHECK(not selection->is_selected());
  CHECK(selection_changes == 3);
  CHECK(old_node == a);
  CHECK(not new_node);
}
