#include <tui++/lookandfeel/TreeUI.h>

#include <tui++/Graphics.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/Tree.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TreeGuide.h>
#include <tui++/tree/TreeCellRenderer.h>
#include <tui++/tree/TreeNode.h>

#include <algorithm>

namespace tui::laf {

// The framework dispatches key events to windows, not to the focus owner, so
// the tree forwards the keys of its own window while it holds the focus.
class TreeUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<Tree> tree;

public:
  explicit KeyForwarder(std::weak_ptr<Tree> const &tree) :
      tree(tree) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto tree = this->tree.lock();
    if (not tree or KeyboardFocusManager::single->get_focus_owner() != tree) {
      return;
    }
    if (auto ui = tree->get_ui()) {
      ui->key_pressed(e);
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

TreeUI::~TreeUI() = default;

void TreeUI::install_ui(std::shared_ptr<Component> const &c) {
  this->tree = static_cast<Tree*>(c.get());
  LookAndFeel::install(c.get(), "Opaque", LookAndFeel::get<bool>("Tree.Opaque", true));
  LookAndFeel::install_colors(c.get(), "Tree.BackgroundColor", "Tree.ForegroundColor");

  auto weak_component = std::weak_ptr<Component> { c };
  this->mouse_pressed_listener = forward_to_ui<TreeUI>(weak_component, &TreeUI::mouse_pressed);
  this->mouse_clicked_listener = forward_to_ui<TreeUI>(weak_component, &TreeUI::mouse_clicked);
  this->focus_listener = forward_to_ui<TreeUI>(weak_component, &TreeUI::focus_changed);
  this->tree->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->tree->add_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
  this->tree->add_listener(this->focus_listener);
  attach_to_window();
}

void TreeUI::uninstall_ui(std::shared_ptr<Component> const &) {
  detach_from_window();
  if (this->tree) {
    this->tree->remove_listener(this->focus_listener);
    this->tree->remove_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
    this->tree->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  }
  this->tree = nullptr;
}

void TreeUI::attach_to_window() {
  if (not this->tree) {
    return;
  }
  auto window = this->tree->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<Tree> { std::static_pointer_cast<Tree>(this->tree->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void TreeUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void TreeUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &tree = static_cast<Tree const &>(*c);
  auto row_count = tree.get_row_count();
  if (row_count == 0) {
    return;
  }

  // The clip is in the tree's local coordinates, the same space
  // get_row_bounds returns, so the first visible row is the band containing
  // the clip top and the last is the first band starting at or below its
  // bottom. Rows have their own heights, so neither end is a division.
  auto clip = g.get_clip_rect();
  auto first = tree.get_row_at(std::max(0, clip.y));
  if (first < 0) {
    return;
  }
  auto selected_node = tree.get_selection_model()->get_selected_node();
  for (auto row = size_t(first); row < row_count; ++row) {
    auto node = tree.get_node_for_row(row);
    auto bounds = tree.get_row_bounds(row);
    if (bounds.y >= clip.y + clip.height) {
      break;
    }
    auto selected = node and selected_node == node;

    // The background is set for every row, not only the selected one: the
    // text backend stores it with each glyph, so a row painted after the
    // selection would otherwise keep the selection band's color.
    if (selected) {
      g.set_background_color(selection_background(tree));
      g.fill_rect(bounds);
    } else {
      g.set_background_color(tree.get_background_color());
    }
    paint_row(g, tree, row, bounds, selected);
  }
}

void TreeUI::paint_row(Graphics &g, Tree const &tree, size_t row, Rectangle const &bounds, bool selected) const {
  auto node = tree.get_node_for_row(row);
  auto depth = tree.get_row_depth(row);
  auto const &value = tree.get_value(node);
  auto text = tree.get_text(node, value);

  auto indent = tree.get_indent();
  auto cell = tree.get_cell_width();
  auto foreground = selected
      ? selection_foreground(tree)
      : tree.get_foreground_color().value_or(Color { WHITE_COLOR });

  g.set_foreground_color(LookAndFeel::get<Color>(&tree, "Tree.HashColor", Color { 128, 128, 128 }));
  paint_tree_guides(g, node, depth, bounds, indent, cell, tree.get_row_height(), tree.is_expanded(node));

  g.set_foreground_color(foreground);
  paint_tree_handle(g, node, tree.is_expanded(node), depth, bounds, indent);

  tree.get_cell_renderer()->paint_cell(g, //
      TreeCellContext { tree, *node, value, text, bounds, tree.get_text_x(depth), tree.get_cell_text_width(row), row, depth, selected, tree.is_expanded(node), tree.is_focus_owner() });
}

Color TreeUI::selection_background(Tree const &tree) const {
  return tree.is_focus_owner()
      ? LookAndFeel::get<Color>(&tree, "Tree.SelectionBackgroundColor", Color { 0, 0, 128 })
      : LookAndFeel::get<Color>(&tree, "Tree.InactiveSelectionBackgroundColor", Color { 192, 192, 192 });
}

Color TreeUI::selection_foreground(Tree const &tree) const {
  return tree.is_focus_owner()
      ? LookAndFeel::get<Color>(&tree, "Tree.SelectionForegroundColor", Color { WHITE_COLOR })
      : LookAndFeel::get<Color>(&tree, "Tree.InactiveSelectionForegroundColor", Color { BLACK_COLOR });
}

void TreeUI::mouse_pressed(MousePressEvent &e) {
  auto *tree = this->tree;
  if (not tree or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  // A press on another row (or on the handle next to the field) commits the
  // row being edited before the press selects its own.
  if (tree->is_editing()) {
    tree->stop_editing(true);
  }
  tree->request_focus(FocusEvent::Cause::MOUSE_EVENT);
  auto row = tree->get_row_at(e.y);
  if (row >= 0) {
    tree->select_row(size_t(row));
    if (handle_hit(e.x, e.y, size_t(row))) {
      toggle_row(size_t(row));
    }
    e.consume();
  }
}

void TreeUI::mouse_clicked(MouseClickEvent &e) {
  auto *tree = this->tree;
  if (not tree or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  if (e.click_count >= 2) {
    auto row = tree->get_row_at(e.y);
    if (row >= 0) {
      toggle_row(size_t(row));
      e.consume();
    }
  }
}

void TreeUI::focus_changed(FocusEvent &) {
  auto *tree = this->tree;
  if (not tree) {
    return;
  }
  // The cell renderer paints the selection differently while the tree owns the
  // focus, so a focus change has to repaint the selected row.
  if (auto selected = tree->get_selection_model()->get_selected_node()) {
    if (auto row = tree->get_row_for_node(selected); row >= 0) {
      tree->repaint(tree->get_row_bounds(size_t(row)));
    }
  }
}

void TreeUI::key_pressed(KeyEvent &e) {
  auto *tree = this->tree;
  if (not tree) {
    return;
  }
  auto page = std::max(1, tree->get_visible_row_count() - 1);
  if (auto viewport = tree->get_viewport()) {
    page = std::max(1, viewport->get_height() / tree->get_row_height() - 1);
  }

  switch (e.get_key_code()) {
  case KeyEvent::VK_UP:
    move_selection(-1);
    e.consume();
    return;
  case KeyEvent::VK_DOWN:
    move_selection(1);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_UP:
    move_selection(-page);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_DOWN:
    move_selection(page);
    e.consume();
    return;
  case KeyEvent::VK_HOME:
    if (tree->get_row_count() > 0) {
      tree->select_row(0);
    }
    e.consume();
    return;
  case KeyEvent::VK_END:
    if (tree->get_row_count() > 0) {
      tree->select_row(tree->get_row_count() - 1);
    }
    e.consume();
    return;
  case KeyEvent::VK_RIGHT: {
    auto node = tree->get_selection_model()->get_selected_node();
    if (node and not node->is_leaf()) {
      if (not tree->is_expanded(node)) {
        tree->set_expanded(node, true);
      } else {
        auto row = tree->get_row_for_node(node);
        if (row >= 0 and row + 1 < int(tree->get_row_count())) {
          tree->select_row(size_t(row + 1)); // the first child follows an expanded node
        }
      }
    }
    e.consume();
    return;
  }
  case KeyEvent::VK_LEFT: {
    auto node = tree->get_selection_model()->get_selected_node();
    if (node) {
      if (tree->is_expanded(node)) {
        tree->set_expanded(node, false);
      } else if (auto parent = node->get_parent()) {
        auto row = tree->get_row_for_node(parent);
        if (row >= 0) {
          tree->select_row(size_t(row));
        }
      }
    }
    e.consume();
    return;
  }
  case KeyEvent::VK_F2:
    tree->start_editing();
    e.consume();
    return;
  case KeyEvent::VK_ENTER: {
    auto node = tree->get_selection_model()->get_selected_node();
    if (node) {
      auto row = tree->get_row_for_node(node);
      if (row >= 0) {
        toggle_row(size_t(row));
      }
    }
    e.consume();
    return;
  }
  default:
    return;
  }
}

void TreeUI::move_selection(int delta) {
  auto *tree = this->tree;
  if (not tree) {
    return;
  }
  auto count = tree->get_row_count();
  if (count == 0) {
    return;
  }
  auto selected = tree->get_selection_model()->get_selected_node();
  auto row = selected ? tree->get_row_for_node(selected) : -1;
  auto target = row < 0 ? (delta > 0 ? 0 : int(count) - 1) : std::clamp(row + delta, 0, int(count) - 1);
  tree->select_row(size_t(target));
}

void TreeUI::toggle_row(size_t row) {
  auto *tree = this->tree;
  if (not tree or row >= tree->get_row_count()) {
    return;
  }
  auto node = tree->get_node_for_row(row);
  if (node and not node->is_leaf()) {
    tree->set_expanded(node, not tree->is_expanded(node));
  }
}

bool TreeUI::handle_hit(int x, int y, size_t row) const {
  return this->tree and this->tree->get_handle_bounds(row).contains(x, y);
}

}
