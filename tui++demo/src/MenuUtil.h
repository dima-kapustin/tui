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

namespace tui::demo {

std::shared_ptr<MenuItem> add_item(std::shared_ptr<Menu> const &menu, std::string text, char mnemonic,
                                        std::function<void()> action,
                                        std::optional<KeyStroke> accelerator = std::nullopt);

std::shared_ptr<CheckBoxMenuItem> add_check_item(std::shared_ptr<Menu> const &menu, std::string text,
                                                      char mnemonic, bool selected,
                                                      std::function<void(bool)> action);

std::shared_ptr<RadioButtonMenuItem> add_radio_item(std::shared_ptr<Menu> const &menu,
                                                         std::shared_ptr<ButtonGroup> const &group,
                                                         std::string text, char mnemonic,
                                                         bool selected, std::function<void()> action);

}
