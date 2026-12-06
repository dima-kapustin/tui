#include <tui++/tree/TreeCellEditor.h>

#include <tui++/Insets.h>
#include <tui++/TextField.h>
#include <tui++/Tree.h>
#include <tui++/Window.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>

#include <algorithm>
#include <string>
#include <utility>

namespace tui {

// The field is the focus owner while it edits, so its own TextFieldKeyForwarder
// handles typing, the arrows and Enter; the window still offers the key to
// every listener, and this one is the editor's Escape cancel.
class TreeCellEditorKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<TreeCellEditor> editor;

public:
  explicit TreeCellEditorKeyForwarder(std::weak_ptr<TreeCellEditor> const &editor) :
      editor(editor) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed or e.get_key_code() != KeyEvent::VK_ESCAPE) {
      return;
    }
    auto editor = this->editor.lock();
    if (not editor or not editor->is_editing()) {
      return;
    }
    if (auto field = editor->get_text_field(); field and field->is_focus_owner()) {
      editor->stop_editing(false);
      e.consume();
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

TreeCellEditor::TreeCellEditor() = default;

TreeCellEditor::~TreeCellEditor() {
  // The tree may already be destroyed, so the teardown touches only the field.
  if (this->field) {
    this->field->set_visible(false);
  }
}

void TreeCellEditor::start_editing(Tree &tree, std::shared_ptr<TreeNode> const &node) {
  if (is_editing()) {
    stop_editing(false);
  }
  auto row = tree.get_row_for_node(node);
  if (not node or row < 0) {
    return;
  }
  auto self = tree.weak_from_this().lock();
  if (not self) {
    return;
  }
  // A programmatic edit of a row below the viewport still has to show it.
  tree.scroll_row_to_visible(size_t(row));

  this->tree = std::static_pointer_cast<Tree>(self);
  this->node = node;

  if (not this->field) {
    this->field = make_component<TextField>();
    // The row text starts at the field's origin; the default TextField margin
    // would shift the edit by a cell and narrow the visible content.
    this->field->set_client_property("TextField.margin", Insets { 0, 0, 0, 0 });
    auto weak_editor = weak_from_this();
    // Enter commits through the field's ActionEvent. The focus-loss commit
    // covers the gestures that move the focus straight to another window (a
    // menu click) without pressing a row first.
    this->field->add_listener([weak_editor](ActionEvent &) {
      if (auto editor = weak_editor.lock()) {
        editor->stop_editing(true);
      }
    });
    this->field->add_listener(FocusEvent::FOCUS_LOST, [weak_editor](FocusEvent &) {
      if (auto editor = weak_editor.lock(); editor and editor->is_editing()) {
        // The component that took the focus keeps it; taking it back here
        // would undo the menu or dialog click that caused the loss.
        editor->stop_editing(true, false);
      }
    });
  }

  if (not this->field->get_parent()) {
    tree.add(this->field);
  }
  this->field->set_visible(true);
  this->field->set_text(tree.get_text(node, tree.get_value(node)));
  this->field->select_all();
  update_bounds();
  this->field->request_input_focus();

  if (auto window = tree.get_containing_window()) {
    this->key_forwarder = std::make_shared<TreeCellEditorKeyForwarder>(weak_from_this());
    window->add_listener(this->key_forwarder);
  }
}

void TreeCellEditor::stop_editing(bool commit) {
  stop_editing(commit, true);
}

void TreeCellEditor::stop_editing(bool commit, bool restore_focus) {
  if (not this->node) {
    return;
  }

  auto field = this->field;
  auto text = field ? field->get_text() : std::string { };
  auto edited_node = std::exchange(this->node, nullptr);
  auto tree = this->tree.lock();
  // The exchange above is what keeps a focus-loss listener fired by the
  // teardown from committing the same edit again.

  if (tree) {
    if (auto window = tree->get_containing_window(); window and this->key_forwarder) {
      window->remove_listener(this->key_forwarder);
    }
  }
  this->key_forwarder.reset();

  if (field) {
    field->set_visible(false);
    if (tree and field->get_parent().get() == tree.get()) {
      tree->remove(field);
    }
  }

  if (commit and tree) {
    auto model = tree->get_model();
    if (model) {
      model->value_changed(edited_node, model->value_from_text(edited_node, text));
    }
  }

  if (tree and restore_focus) {
    tree->request_focus(FocusEvent::Cause::ACTIVATION);
  }
  this->tree.reset();
}

bool TreeCellEditor::is_editing() const {
  return this->node != nullptr;
}

std::shared_ptr<TreeNode> TreeCellEditor::get_node() const {
  return this->node;
}

std::shared_ptr<Tree> TreeCellEditor::get_tree() const {
  return this->tree.lock();
}

std::shared_ptr<TextField> TreeCellEditor::get_text_field() const {
  return this->field;
}

void TreeCellEditor::update_bounds() {
  auto tree = this->tree.lock();
  if (not tree or not this->node or not this->field) {
    return;
  }
  auto row = tree->get_row_for_node(this->node);
  if (row < 0) {
    return;
  }

  auto row_bounds = tree->get_row_bounds(size_t(row));
  auto x = row_bounds.x + tree->get_text_x(tree->get_row_depth(size_t(row)));
  // A tall row keeps its editor one base line at the row top.
  auto height = std::min(row_bounds.height, tree->get_row_height());
  auto bounds = Rectangle { x, row_bounds.y, std::max(tree->get_cell_width(), row_bounds.right() - x), height };
  if (this->field->get_bounds() != bounds) {
    this->field->set_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
  }
}

}
