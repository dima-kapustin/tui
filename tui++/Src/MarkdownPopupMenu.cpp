#include <tui++/MarkdownPopupMenu.h>

#include <tui++/MenuItem.h>
#include <tui++/MarkdownView.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/PopupMenuUI.h>

#include <functional>

namespace tui {

namespace laf {

// The menu's rows ask the view for their enablement and label whenever the
// menu is about to show, so a selection made after the popup was created is
// reflected in the first paint.
class MarkdownPopupMenuUI final: public PopupMenuUI {
  MarkdownPopupMenu *menu = nullptr;
  std::function<void(PopupMenuEvent &)> popup_listener;

  void popup_event(PopupMenuEvent &e) {
    if (this->menu and e.id == PopupMenuEvent::BECOMES_VISIBLE) {
      this->menu->refresh_actions();
    }
  }

public:
  void install_ui(std::shared_ptr<Component> const &c) override {
    PopupMenuUI::install_ui(c);
    this->menu = static_cast<MarkdownPopupMenu *>(c.get());
    this->popup_listener = forward_to_ui<MarkdownPopupMenuUI>(std::weak_ptr<Component> { c }, &MarkdownPopupMenuUI::popup_event);
    this->menu->add_listener(this->popup_listener);
  }

  void uninstall_ui(std::shared_ptr<Component> const &c) override {
    if (this->menu) {
      this->menu->remove_listener(this->popup_listener);
    }
    this->menu = nullptr;
    PopupMenuUI::uninstall_ui(c);
  }
};

}

MarkdownPopupMenu::MarkdownPopupMenu(std::shared_ptr<MarkdownView> const &view) :
    view(view) {
}

std::shared_ptr<MenuItem> MarkdownPopupMenu::add_action(std::string const &name, std::function<bool(MarkdownView const &)> can_do, std::function<void(MarkdownView &)> do_it, std::function<std::string(MarkdownView const &)> label) {
  auto action = std::make_shared<detail::MarkdownPopupAction>(name, this->view.lock(), std::move(can_do), std::move(do_it), std::move(label));
  this->actions.emplace_back(action);
  return add(action);
}

void MarkdownPopupMenu::init() {
  PopupMenu::init();

  // The rows are built here rather than in the constructor: adding children
  // reaches back for the menu's own shared_ptr, which does not exist yet while
  // the constructor runs.
  auto copy = add_action("Copy", [](MarkdownView const &view) { return view.has_selection(); }, [](MarkdownView &view) { view.copy(); });
  copy->set_accelerator(KeyStroke { KeyEvent::VK_C, InputEvent::CTRL_DOWN });
  add_action("Copy Block", [](MarkdownView const &view) { return view.can_select_block(); }, [](MarkdownView &view) { view.copy_block(); });
  add_separator();
  add_action("Select Block", [](MarkdownView const &view) { return view.can_select_block(); }, [](MarkdownView &view) { view.select_block(); });
  add_action("Collapse", [](MarkdownView const &view) { return view.get_context_details() != nullptr; }, [](MarkdownView &view) {
    if (auto block = view.get_context_details()) {
      view.set_collapsed(*block, not view.is_collapsed(*block));
    }
  }, [](MarkdownView const &view) {
    auto block = view.get_context_details();
    return block and view.is_collapsed(*block) ? std::string("Expand") : std::string("Collapse");
  });
  auto select_all = add_action("Select All", [](MarkdownView const &) { return true; }, [](MarkdownView &view) { view.select_all(); });
  select_all->set_accelerator(KeyStroke { KeyEvent::VK_A, InputEvent::CTRL_DOWN });
}

std::shared_ptr<laf::ComponentUI> MarkdownPopupMenu::create_ui() {
  return std::make_shared<laf::MarkdownPopupMenuUI>();
}

void MarkdownPopupMenu::refresh_actions() {
  for (auto &&action : this->actions) {
    action->refresh();
  }
}

std::shared_ptr<MarkdownPopupMenu> create_markdown_popup_menu(std::shared_ptr<MarkdownView> const &view) {
  return make_component<MarkdownPopupMenu>(view);
}

}
