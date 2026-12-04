#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace tui {

class ButtonGroup;
class Component;
class Frame;
class Menu;

}

namespace tui::laf {

// The standard Look and Feel menu: Text and Sixel radio items, the current one
// selected. The group must stay alive for the menu items' models.
struct LookAndFeelMenu {
  std::shared_ptr<Menu> menu;
  std::shared_ptr<ButtonGroup> group;
};

// Builds the menu above. Choosing a backend different from `current` closes
// the menu popup and calls `request` with "text" or "sixel"; the caller stops
// the event loop and applies the switch after it returns.
LookAndFeelMenu create_look_and_feel_menu(std::string_view current, std::function<void(std::string)> request);

// Reinstalls the current look-and-feel on `root` and every descendant. Menus
// update their popups and combo boxes their dropdowns as part of the walk.
void update_ui_tree(Component &root);

// Reattaches a visible frame to the screen created by Terminal::set_type:
// sizes it to the screen, registers it and repaints. Call after
// Terminal::set_type and update_ui_tree, while the event loop is stopped.
void reattach_frame(std::shared_ptr<Frame> const &frame);

}
