#pragma once

#include <tui++/KeyStroke.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace tui {
class Menu;
class MenuItem;
class CheckBoxMenuItem;
class RadioButtonMenuItem;
class ButtonGroup;
}

namespace demo {

std::shared_ptr<tui::MenuItem> add_item(std::shared_ptr<tui::Menu> const &menu, std::string text, char mnemonic,
                                        std::function<void()> action,
                                        std::optional<tui::KeyStroke> accelerator = std::nullopt);

std::shared_ptr<tui::CheckBoxMenuItem> add_check_item(std::shared_ptr<tui::Menu> const &menu, std::string text,
                                                      char mnemonic, bool selected,
                                                      std::function<void(bool)> action);

std::shared_ptr<tui::RadioButtonMenuItem> add_radio_item(std::shared_ptr<tui::Menu> const &menu,
                                                         std::shared_ptr<tui::ButtonGroup> const &group,
                                                         std::string text, char mnemonic,
                                                         bool selected, std::function<void()> action);

}
