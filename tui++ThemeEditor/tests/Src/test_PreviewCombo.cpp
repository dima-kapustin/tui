// The Preview column paints detached samples and forwards pointer events to
// them: a ComboBox sample opens its dropdown on a press.

#include "ThemeEditor.h"
#include "ThemeTreeModel.h"

#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TreeTable.h>
#include <tui++/Window.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>

#include <cassert>
#include <chrono>
#include <memory>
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

std::shared_ptr<Window> find_popup() {
  for (auto y = 0; y < screen.get_height(); ++y) {
    for (auto x = 0; x < screen.get_width(); ++x) {
      if (auto window = screen.get_window_at(x, y); window and window->get_type() == WindowType::POPUP) {
        return window;
      }
    }
  }
  return { };
}

void test_preview_combo() {
  terminal.set_type("text");
  auto requested = std::make_shared<std::string>();
  auto app = editor::ThemeEditor::build("text", requested, "default");
  auto frame = app->get_frame();
  frame->set_visible(true);
  frame->validate();

  auto table = std::dynamic_pointer_cast<TreeTable>(find_by_name(frame, "theme tree table"));
  assert(table);
  auto model = std::dynamic_pointer_cast<editor::ThemeTreeModel>(table->get_tree_table_model());
  assert(model);
  auto combo = find_item(model->get_root_item(), "ComboBox");
  assert(combo);

  auto row = table->get_row_for_node(combo);
  table->scroll_cell_to_visible(row, 2);
  frame->validate();

  auto cell = table->get_cell_bounds(row, 2);
  assert(not cell.empty());
  assert(not find_popup());

  // A press on the sample's face reaches the detached ComboBox through the
  // table's preview forwarding, and its dropdown opens.
  auto press = MousePressEvent { table, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, cell.x + 1, cell.y + cell.height / 2, false };
  table->dispatch_event(press);
  while (auto event = screen.get_event_queue().pop(std::chrono::milliseconds(50))) {
    frame->dispatch_event(*event);
  }

  auto popup = find_popup();
  assert(popup);
  popup->set_visible(false);
}

}

void test_PreviewCombo() {
  test_preview_combo();
}
