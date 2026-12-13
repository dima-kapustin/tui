#include "MenuUtil.h"

#include <tui++/AbstractButton.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/KeyStroke.h>
#include <tui++/Menu.h>
#include <tui++/MenuItem.h>
#include <tui++/RadioButtonMenuItem.h>

namespace demo {


std::shared_ptr<tui::MenuItem> add_item(std::shared_ptr<tui::Menu> const &menu, std::string text, char mnemonic,
                                        std::function<void()> action,
                                        std::optional<tui::KeyStroke> accelerator) {
  auto item = mnemonic ? tui::make_component<tui::MenuItem>(std::move(text), tui::Char { mnemonic })
                       : tui::make_component<tui::MenuItem>(std::move(text));
  if (accelerator) {
    item->set_accelerator(*accelerator);
  }
  auto weak_menu = std::weak_ptr<tui::Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](tui::ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

std::shared_ptr<tui::CheckBoxMenuItem> add_check_item(std::shared_ptr<tui::Menu> const &menu, std::string text,
                                                      char mnemonic, bool selected,
                                                      std::function<void(bool)> action) {
  auto item = mnemonic ? tui::make_component<tui::CheckBoxMenuItem>(std::move(text), tui::Char { mnemonic })
                       : tui::make_component<tui::CheckBoxMenuItem>(std::move(text));
  item->set_selected(selected);
  auto weak_menu = std::weak_ptr<tui::Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](tui::ActionEvent &e) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    auto button = std::static_pointer_cast<tui::AbstractButton>(e.source);
    action(button->is_selected());
  });
  menu->add(item);
  return item;
}

std::shared_ptr<tui::RadioButtonMenuItem> add_radio_item(std::shared_ptr<tui::Menu> const &menu,
                                                         std::shared_ptr<tui::ButtonGroup> const &group,
                                                         std::string text, char mnemonic,
                                                         bool selected, std::function<void()> action) {
  auto item = mnemonic ? tui::make_component<tui::RadioButtonMenuItem>(std::move(text), tui::Char { mnemonic })
                       : tui::make_component<tui::RadioButtonMenuItem>(std::move(text));
  group->add(item);
  item->set_selected(selected);
  auto weak_menu = std::weak_ptr<tui::Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](tui::ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

}
