// The Preview column reads the edited document while the editor keeps the
// theme it applied; Apply Edited Theme installs the document for the editor.

#include "ThemeActions.h"
#include "ThemeEditor.h"
#include "ThemeTreeModel.h"

#include <tui++/CellValue.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Rectangle.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TreeTable.h>
#include <tui++/Viewport.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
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
#include <string_view>

namespace {

using namespace tui;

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

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

bool has_color(util::PaintSnapshot const &snapshot, Rectangle const &cell, Color const &color) {
  for (auto y = cell.y; y < cell.y + cell.height; ++y) {
    for (auto x = cell.x; x < cell.x + cell.width; ++x) {
      auto const &pixel = snapshot.at(x, y);
      if (pixel.foreground == color or pixel.background == color) {
        return true;
      }
    }
  }
  return false;
}

void run_preview_theme() {
  auto requested = std::make_shared<std::string>();
  auto app = editor::ThemeEditor::build("text", requested, "light");
  auto frame = app->get_frame();
  frame->set_visible(true);
  frame->validate();

  auto table = std::dynamic_pointer_cast<TreeTable>(find_by_name(frame, "theme tree table"));
  assert(table);
  auto model = std::dynamic_pointer_cast<editor::ThemeTreeModel>(table->get_tree_table_model());
  assert(model);

  // The root is a view holder: its children open the view, Global first, and
  // the root itself has no row.
  assert(not table->is_root_visible());
  assert(table->get_row_for_node(model->get_root_item()) < 0);
  auto global = model->get_root_item()->children.front();
  assert(global->is_global());
  assert(table->get_node_at_row(0) == global);

  auto split = find_item(model->get_root_item(), "SplitPane");
  auto pane = find_item(model->get_root_item(), "SplitPane.Pane");
  auto border = find_item(model->get_root_item(), "SplitPane.Pane.Border");
  auto color = find_item(model->get_root_item(), "SplitPane.Pane.Border.Color");
  assert(split and pane and border and color);

  table->set_expanded(split, true);
  table->set_expanded(pane, true);
  table->set_expanded(border, true);
  frame->validate();

  auto editor_color = laf::LookAndFeel::get<std::optional<Color>>("SplitPane.Pane.Border.Color");
  assert(editor_color);

  auto preview_cell = [&] {
    auto row = table->get_row_for_node(find_item(model->get_root_item(), "SplitPane"));
    assert(row >= 0);
    table->scroll_cell_to_visible(size_t(row), 2);
    frame->validate();
    auto cell = table->get_cell_bounds(size_t(row), 2);
    assert(not cell.empty());
    // The table reports table-local cells; PaintSnapshot uses screen cells.
    auto origin = convert_point_to_screen(cell.x, cell.y, table);
    return Rectangle { origin.x, origin.y, cell.width, cell.height };
  };

  auto cell = preview_cell();
  auto before = util::PaintSnapshot::capture(screen.get_size());
  assert(not has_color(before, cell, Color { 0x12, 0x34, 0x56 }));

  auto color_row = table->get_row_for_node(color);
  assert(color_row >= 0);
  table->select_cell(size_t(color_row), 1);
  frame->validate();
  auto scroll = std::dynamic_pointer_cast<ScrollPane>(find_by_name(frame, "theme scroll pane"));
  assert(scroll);
  auto viewport = scroll->get_viewport();
  assert(viewport);
  auto pos_before = viewport->get_view_position();
  auto value_before = table->get_cell_bounds(size_t(color_row), 1);

  model->value_changed(color, 1, CellValue("#123456"));
  drain();
  frame->validate();
  auto pos_after = viewport->get_view_position();
  auto value_after = table->get_cell_bounds(size_t(color_row), 1);
  // A color edit changes no size: the tree's rows and scroll stay put.
  assert(pos_after.x == pos_before.x and pos_after.y == pos_before.y);
  assert(value_after.x == value_before.x and value_after.y == value_before.y);
  cell = preview_cell();
  auto after = util::PaintSnapshot::capture(screen.get_size());
  assert(has_color(after, cell, Color { 0x12, 0x34, 0x56 }));
  assert(laf::LookAndFeel::get<std::optional<Color>>("SplitPane.Pane.Border.Color") == editor_color);

  // Removing the property with '-' rebuilds the model; the tree must keep its
  // scroll and the row's position as well.
  auto color_after = find_item(model->get_root_item(), "SplitPane.Pane.Border.Color");
  assert(color_after);
  auto color_actions = editor::row_actions(color_after.get());
  auto revert_slot = std::find_if(color_actions.begin(), color_actions.end(), [](editor::RowActionButton const &button) {
    return button.action == editor::RowAction::REVERT_PROPERTY;
  });
  assert(revert_slot != color_actions.end());
  auto revert_row = table->get_row_for_node(color_after);
  assert(revert_row >= 0);
  auto tree_column = table->get_tree_column();
  auto action_bounds = table->get_cell_bounds(size_t(revert_row), tree_column);
  auto unit = std::max(1, table->get_cell_width());
  auto action_start = editor::row_action_start(action_bounds.width, unit, color_actions.size());
  auto slot = size_t(std::distance(color_actions.begin(), revert_slot));
  auto action_x = action_bounds.x + action_start + int(slot) * 2 * unit + unit / 2;
  auto action_y = action_bounds.y + action_bounds.height / 2;
  auto revert_view = viewport->get_view_position();
  auto revert_cell = table->get_cell_bounds(size_t(revert_row), 1);

  auto revert_click = MouseClickEvent { table, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, action_x, action_y, 1, false };
  table->dispatch_event(revert_click);
  drain();
  frame->validate();
  model = std::dynamic_pointer_cast<editor::ThemeTreeModel>(table->get_tree_table_model());
  assert(model);
  color_after = find_item(model->get_root_item(), "SplitPane.Pane.Border.Color");
  assert(color_after and color_after->is_removed());
  auto revert_row_after = table->get_row_for_node(color_after);
  assert(revert_row_after >= 0);
  auto revert_position = viewport->get_view_position();
  auto revert_cell_after = table->get_cell_bounds(size_t(revert_row_after), 1);
  assert(revert_position == revert_view);
  assert(revert_cell_after == revert_cell);

  // A chrome value edits the preview only; Apply installs it for the editor.
  auto frame_color = find_item(model->get_root_item(), "Frame.BackgroundColor");
  assert(frame_color);
  auto editor_frame = laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor");
  assert(editor_frame);

  model->value_changed(frame_color, 1, CellValue("#654321"));
  drain();
  frame->validate();
  assert(laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor") == editor_frame);

  app->apply_edited_theme();
  drain();
  frame->validate();
  assert((laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor") == Color { 0x65, 0x43, 0x21 }));
}

}

void test_PreviewTheme() {
  // The text screen paints its frame to std::cout; the suite reports through
  // stderr, so keep the regression log to the result line.
  auto painted = std::ostringstream { };
  auto *saved = std::cout.rdbuf(painted.rdbuf());
  terminal.set_type("text");
  run_preview_theme();
  std::cout.rdbuf(saved);
}
