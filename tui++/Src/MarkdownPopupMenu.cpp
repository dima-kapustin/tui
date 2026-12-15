#include <tui++/MarkdownPopupMenu.h>

#include <tui++/MenuItem.h>
#include <tui++/MarkdownView.h>

#include <tui++/event/KeyEvent.h>

namespace tui {

MarkdownPopupMenu::MarkdownPopupMenu(std::shared_ptr<MarkdownView> const &view) :
    view(view) {
}

void MarkdownPopupMenu::init() {
  PopupMenu::init();

  // The rows are built here rather than in the constructor: adding children
  // reaches back for the menu's own shared_ptr, which does not exist yet while
  // the constructor runs.
  auto add_row = [this](std::string const &label, std::function<bool(MarkdownView const &)> can_do, std::function<void(MarkdownView &)> do_it, std::function<std::string(MarkdownView const &)> get_label = { }) {
    auto action = std::make_shared<detail::MarkdownPopupAction>(label, this->view.lock(), std::move(can_do), std::move(do_it), std::move(get_label));
    this->actions.emplace_back(action);
    return add(action);
  };

  auto copy = add_row("Copy", [](MarkdownView const &view) { return view.has_selection(); }, [](MarkdownView &view) { view.copy(); });
  copy->set_accelerator(KeyStroke { KeyEvent::VK_C, InputEvent::CTRL_DOWN });
  add_row("Copy Block", [](MarkdownView const &view) { return view.can_select_block(); }, [](MarkdownView &view) { view.copy_block(); });
  add_separator();
  add_row("Select Block", [](MarkdownView const &view) { return view.can_select_block(); }, [](MarkdownView &view) { view.select_block(); });
  add_row("Collapse", [](MarkdownView const &view) { return view.get_context_details() != nullptr; }, [](MarkdownView &view) {
    if (auto block = view.get_context_details()) {
      view.set_collapsed(*block, not view.is_collapsed(*block));
    }
  }, [](MarkdownView const &view) {
    auto block = view.get_context_details();
    return block and view.is_collapsed(*block) ? std::string("Expand") : std::string("Collapse");
  });
  auto select_all = add_row("Select All", [](MarkdownView const &) { return true; }, [](MarkdownView &view) { view.select_all(); });
  select_all->set_accelerator(KeyStroke { KeyEvent::VK_A, InputEvent::CTRL_DOWN });

  // The rows' enablement is a property of the moment the menu is shown: the
  // selection Copy would copy may have been made after the popup was created.
  // BECOMES_VISIBLE fires before the popup window is shown, so the first paint
  // already has the right rows.
  add_listener([this](PopupMenuEvent &e) {
    if (e.id == PopupMenuEvent::BECOMES_VISIBLE) {
      refresh_actions();
    }
  });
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
