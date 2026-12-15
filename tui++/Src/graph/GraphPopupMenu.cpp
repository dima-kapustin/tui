#include <tui++/graph/GraphPopupMenu.h>

#include <tui++/graph/GraphView.h>
#include <tui++/KeyStroke.h>
#include <tui++/MenuItem.h>

#include <tui++/event/KeyEvent.h>

namespace tui {

GraphPopupMenu::GraphPopupMenu(std::shared_ptr<GraphView> const &view) :
    view(view) {
}

void GraphPopupMenu::init() {
  PopupMenu::init();

  // The rows are built here rather than in the constructor: adding children
  // reaches back for the menu's own shared_ptr, which does not exist yet while
  // the constructor runs.
  auto add_row = [this](std::string const &label, std::function<bool(GraphView const &)> can_do,
                        std::function<void(GraphView &)> do_it) {
    auto action = std::make_shared<detail::GraphPopupAction>(label, this->view.lock(), std::move(can_do), std::move(do_it));
    this->actions.emplace_back(action);
    return add(action);
  };

  auto copy = add_row("Copy", [](GraphView const &view) { return view.has_selection(); }, [](GraphView &view) { view.copy(); });
  copy->set_accelerator(KeyStroke { KeyEvent::VK_C, InputEvent::CTRL_DOWN });
  add_row("Copy Label", [](GraphView const &view) { return view.has_context_label(); }, [](GraphView &view) { view.copy_label(); });
  add_separator();
  add_row("Select Label", [](GraphView const &view) { return view.has_context_label(); }, [](GraphView &view) { view.select_label(); });
  auto select_all = add_row("Select All", [](GraphView const &) { return true; }, [](GraphView &view) { view.select_all(); });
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

void GraphPopupMenu::refresh_actions() {
  for (auto &&action : this->actions) {
    action->refresh();
  }
}

std::shared_ptr<GraphPopupMenu> create_graph_popup_menu(std::shared_ptr<GraphView> const &view) {
  return make_component<GraphPopupMenu>(view);
}

}
