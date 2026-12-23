#include <tui++/TextPopupMenu.h>

#include <tui++/Clipboard.h>
#include <tui++/TextComponent.h>
#include <tui++/lookandfeel/PopupMenuUI.h>

namespace tui {

namespace laf {

// The menu's rows ask the text component for their enablement whenever the
// menu is about to show, so a selection made after the popup was created is
// reflected in the first paint.
class TextPopupMenuUI final: public PopupMenuUI {
  TextPopupMenu *menu = nullptr;
  std::function<void (PopupMenuEvent &)> popup_listener;

  void popup_event(PopupMenuEvent &e) {
    if (this->menu and e.id == PopupMenuEvent::BECOMES_VISIBLE) {
      this->menu->refresh_actions();
    }
  }

public:
  void install_ui(std::shared_ptr<Component> const &c) override {
    PopupMenuUI::install_ui(c);
    this->menu = static_cast<TextPopupMenu *>(c.get());
    this->popup_listener = forward_to_ui<TextPopupMenuUI>(std::weak_ptr<Component> { c }, &TextPopupMenuUI::popup_event);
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

TextPopupMenu::TextPopupMenu(std::shared_ptr<TextComponent> const &target) :
    target(target) {
}

void TextPopupMenu::init() {
  PopupMenu::init();

  // The rows are built here rather than in the constructor: adding children
  // reaches back for the menu's own shared_ptr (the hierarchy events,
  // invalidate()), which does not exist yet while the constructor runs.
  auto add_row = [this](std::string const &label, std::function<bool(TextComponent const&)> can_do, std::function<void(TextComponent&)> do_it) {
    auto action = std::make_shared<detail::TextPopupAction>(label, this->target.lock(), std::move(can_do), std::move(do_it));
    this->actions.emplace_back(action);
    add(action);
  };

  add_row("Undo", [](TextComponent const &t) { return t.can_undo(); }, [](TextComponent &t) { t.undo(); });
  add_row("Redo", [](TextComponent const &t) { return t.can_redo(); }, [](TextComponent &t) { t.redo(); });
  add_separator();

  add_row("Cut", [](TextComponent const &t) { return t.is_editable() and t.has_selection(); }, [](TextComponent &t) { t.cut(); });
  add_row("Copy", [](TextComponent const &t) { return t.has_selection(); }, [](TextComponent &t) { t.copy(); });
  add_row("Paste", [](TextComponent const &t) { return t.is_editable() and Clipboard::has_text(); }, [](TextComponent &t) { t.paste(); });
  add_row("Delete", [](TextComponent const &t) { return t.is_editable(); }, [](TextComponent &t) { t.delete_forward(); });
  add_separator();

  add_row("Select All", [](TextComponent const &) { return true; }, [](TextComponent &t) { t.select_all(); });
}

std::shared_ptr<laf::ComponentUI> TextPopupMenu::create_ui() {
  return std::make_shared<laf::TextPopupMenuUI>();
}

void TextPopupMenu::refresh_actions() {
  for (auto &&action : this->actions) {
    action->refresh();
  }
}

std::shared_ptr<TextPopupMenu> create_text_popup_menu(std::shared_ptr<TextComponent> const &target) {
  return make_component<TextPopupMenu>(target);
}

}
