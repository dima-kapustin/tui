#include <tui++/lookandfeel/LiveSwitch.h>

#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Menu.h>
#include <tui++/MenuSelectionManager.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>

#include <tui++/event/ActionEvent.h>

namespace tui::laf {

LookAndFeelMenu create_look_and_feel_menu(std::string_view current, std::function<void(std::string)> request,
                                          std::string_view title, Char mnemonic) {
  auto menu = make_component<Menu>(std::string(title), mnemonic);
  auto group = std::make_shared<ButtonGroup>();

  // Shared, not captured by value: the menu outlives the switch, so the next
  // pick must compare against the backend that was actually requested.
  auto selected = std::make_shared<std::string>(current);

  auto add_item = [&](std::string text, Char mnemonic, std::string target) {
    auto item = make_component<RadioButtonMenuItem>(text, mnemonic);
    group->add(item);
    item->add_listener([weak_menu = std::weak_ptr<Menu> { menu }, target, selected, request](ActionEvent &) {
      if (target != *selected) {
        *selected = target;
        if (auto menu = weak_menu.lock()) {
          menu->set_popup_menu_visible(false);
        }
        request(target);
      }
    });
    menu->add(item);
    return item;
  };

  auto text = add_item("Text", Char { 'T' }, "text");
  auto sixel = add_item("Sixel", Char { 'S' }, "sixel");

  if (*selected == "text") {
    text->set_selected(true);
  } else if (*selected == "sixel") {
    sixel->set_selected(true);
  }

  return { menu, group };
}

void update_ui_tree(Component &root) {
  root.update_ui();
  // Reinstalling the UI drops the measurements the old backend cached. Off the
  // event dispatch thread update_ui's own revalidate is a no-op, so drop them
  // here: the first paint after a switch otherwise lays the tree out with the
  // old backend's sizes.
  root.invalidate();
  for (auto &&child : root.get_components()) {
    if (child) {
      update_ui_tree(*child);
    }
  }
}

void reattach_frame(std::shared_ptr<Frame> const &frame) {
  MenuSelectionManager::single->clear_selected_path();
  frame->set_size(screen.get_size());
  frame->set_visible(true);
  screen.revalidate_windows();
  screen.refresh();
}

}
