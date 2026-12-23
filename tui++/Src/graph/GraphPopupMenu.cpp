#include <tui++/graph/GraphPopupMenu.h>

#include <tui++/graph/GraphView.h>
#include <tui++/KeyStroke.h>
#include <tui++/MenuItem.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/PopupMenuUI.h>

namespace tui {

namespace laf {

// The menu's rows ask the view for their enablement whenever the menu is about
// to show, so a selection made after the popup was created is reflected in
// the first paint.
class GraphPopupMenuUI final: public PopupMenuUI {
  GraphPopupMenu *menu = nullptr;
  std::function<void (PopupMenuEvent &)> popup_listener;

  void popup_event(PopupMenuEvent &e) {
    if (this->menu and e.id == PopupMenuEvent::BECOMES_VISIBLE) {
      this->menu->refresh_actions();
    }
  }

public:
  void install_ui(std::shared_ptr<Component> const &c) override {
    PopupMenuUI::install_ui(c);
    this->menu = static_cast<GraphPopupMenu *>(c.get());
    this->popup_listener = forward_to_ui<GraphPopupMenuUI>(std::weak_ptr<Component> { c }, &GraphPopupMenuUI::popup_event);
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
}

std::shared_ptr<laf::ComponentUI> GraphPopupMenu::create_ui() {
  return std::make_shared<laf::GraphPopupMenuUI>();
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
