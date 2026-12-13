// The row-action overlay is not only paint: a click on a glyph must run the
// command the glyph advertises. The tree column's right edge maps a click to
// the same action list the renderer drew.

#include "ThemeActions.h"
#include "ThemeEditor.h"
#include "ThemeTreeModel.h"

#include <tui++/Attributes.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TreeTable.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/table/TableCellEditor.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/PaintSnapshot.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace tui;

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

std::shared_ptr<Component> find_by_name(std::shared_ptr<Component> const &node, std::string const &name) {
  if (node->get_name() == name) {
    return node;
  }
  for (auto i = size_t { 0 }; i != node->get_component_count(); ++i) {
    if (auto found = find_by_name(node->get_component(i), name)) {
      return found;
    }
  }
  return { };
}

std::shared_ptr<editor::ThemeItemNode> find_item(std::shared_ptr<editor::ThemeItemNode> const &node, std::string_view path) {
  if (node->path == path) {
    return node;
  }
  for (auto const &child : node->children) {
    if (auto found = find_item(child, path)) {
      return found;
    }
  }
  return { };
}

bool has_struck_text(util::PaintSnapshot const &snapshot, std::string_view text) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x + int(text.size()) <= size.width; ++x) {
      auto match = true;
      for (auto k = std::size_t { 0 }; k != text.size(); ++k) {
        if (snapshot.at(x + int(k), y).glyph != std::string(1, text[k])) {
          match = false;
          break;
        }
      }
      if (match) {
        return snapshot.at(x, y).attributes & Attribute::CROSSED_OUT;
      }
    }
  }
  return false;
}

size_t slot_of(std::vector<editor::RowActionButton> const &actions, editor::RowAction action) {
  for (auto i = size_t { 0 }; i != actions.size(); ++i) {
    if (actions[i].action == action) {
      return i;
    }
  }
  return actions.size();
}

void run_clicks() {
  auto requested = std::make_shared<std::string>();
  auto app = editor::ThemeEditor::build("text", requested, "light");
  auto frame = app->get_frame();
  frame->set_visible(true);
  frame->validate();

  auto table = std::dynamic_pointer_cast<TreeTable>(find_by_name(frame, "theme tree table"));
  assert(table);

  auto model = std::dynamic_pointer_cast<editor::ThemeTreeModel>(table->get_tree_table_model());
  assert(model);
  auto font = find_item(model->get_root_item(), "Font");
  assert(font);

  auto click_action = [&](std::shared_ptr<editor::ThemeItemNode> const &node, editor::RowAction action) {
    auto actions = editor::row_actions(node.get());
    auto slot = slot_of(actions, action);
    assert(slot < actions.size());

    auto row = size_t(table->get_row_for_node(node));
    auto column = table->get_tree_column();
    auto bounds = table->get_cell_bounds(row, column);
    auto unit = std::max(1, table->get_cell_width());
    auto start = editor::row_action_start(bounds.width, unit, actions.size());
    auto x = bounds.x + start + int(slot) * 2 * unit + unit / 2;
    auto y = bounds.y + bounds.height / 2;

    auto move = MouseMoveEvent { table, InputEvent::NO_MODIFIERS, x, y };
    table->dispatch_event(move);
    auto click = MouseClickEvent { table, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, x, y, 1, false };
    table->dispatch_event(click);
    drain();
  };

  // R on the Font default starts the in-place name edit in the Object column.
  click_action(font, editor::RowAction::RENAME);
  auto active = table->get_cell_editor();
  auto cell = active ? active->get_cell() : std::nullopt;
  assert(table->is_editing() and cell and cell->column == 0);
  table->stop_editing(false);

  // The property row exists only while its block is expanded.
  auto size = find_item(model->get_root_item(), "Font.Size");
  assert(size);
  table->set_expanded(font, true);
  frame->validate();

  // - on an own property reverts its line by removing it from the document,
  // but the view keeps the row struck out so '+' can restore it. The edit
  // rebuilds the model, so the new one is read back from the table.
  click_action(size, editor::RowAction::REVERT_PROPERTY);
  model = std::dynamic_pointer_cast<editor::ThemeTreeModel>(table->get_tree_table_model());
  assert(model);
  auto reverted = find_item(model->get_root_item(), "Font.Size");
  assert(reverted and reverted->is_removed());
  assert(reverted->raw_value() == "16");
  auto reverted_actions = editor::row_actions(reverted.get());
  assert(reverted_actions.size() == 1 and reverted_actions.front().action == editor::RowAction::ADD_PROPERTY);
  assert(has_struck_text(util::PaintSnapshot::capture(screen.get_size()), "16"));

  // + puts the same property back without a prompt.
  click_action(reverted, editor::RowAction::ADD_PROPERTY);
  model = std::dynamic_pointer_cast<editor::ThemeTreeModel>(table->get_tree_table_model());
  assert(model);
  auto restored = find_item(model->get_root_item(), "Font.Size");
  assert(restored and not restored->is_removed());
  assert(restored->raw_value() == "16");
}

}

void test_RowActionClicks() {
  terminal.set_type("text");

  // The text screen paints its frame to std::cout; the suite reports through
  // stderr, so keep the regression log to the result line.
  auto painted = std::ostringstream { };
  auto *saved = std::cout.rdbuf(painted.rdbuf());
  run_clicks();
  std::cout.rdbuf(saved);
}
