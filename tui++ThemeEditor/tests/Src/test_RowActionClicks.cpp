// The row-action overlay is not only paint: a click on a glyph must run the
// command the glyph advertises. The tree column's right edge maps a click to
// the same action list the renderer drew.

#include "ThemeActions.h"
#include "ThemeEditor.h"
#include "ThemeTreeModel.h"

#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TreeTable.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/table/TableCellEditor.h>
#include <tui++/terminal/Terminal.h>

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
  auto app = editor::ThemeEditor::build("text", requested, "default");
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

  // - on an own property reverts its line by removing it from the document.
  // The edit rebuilds the model, so the new one is read back from the table.
  click_action(size, editor::RowAction::REVERT_PROPERTY);
  model = std::dynamic_pointer_cast<editor::ThemeTreeModel>(table->get_tree_table_model());
  assert(model);
  assert(not find_item(model->get_root_item(), "Font.Size"));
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
