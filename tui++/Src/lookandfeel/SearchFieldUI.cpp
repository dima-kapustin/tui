#include <tui++/lookandfeel/SearchFieldUI.h>

#include <tui++/IconButton.h>
#include <tui++/SearchField.h>
#include <tui++/TextField.h>
#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>

namespace tui::laf {

// The framework dispatches keys to windows, not to the focus owner, so the
// box forwards Escape from its window while the field holds the focus.
class SearchFieldUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<SearchField> search;

public:
  explicit KeyForwarder(std::weak_ptr<SearchField> const &search) :
      search(search) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto search = this->search.lock();
    if (search and search->get_field() and search->get_field()->is_focus_owner()) {
      if (auto ui = search->get_ui()) {
        ui->key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

SearchFieldUI::~SearchFieldUI() {
  detach_from_window();
}

void SearchFieldUI::install_ui(std::shared_ptr<Component> const &c) {
  this->search = static_cast<SearchField *>(c.get());
  auto weak_component = std::weak_ptr<Component> { c };
  this->field_listener = forward_to_ui<SearchFieldUI>(weak_component, &SearchFieldUI::text_changed);
  this->search->get_field()->add_listener(this->field_listener);
  auto weak_search = std::weak_ptr<SearchField> { std::static_pointer_cast<SearchField>(this->search->shared_from_this()) };
  this->search->get_clear_button()->set_action([weak_search] {
    if (auto search = weak_search.lock()) {
      search->clear();
      search->get_field()->request_focus(FocusEvent::Cause::ACTIVATION);
    }
  });
  attach_to_window();
}

void SearchFieldUI::uninstall_ui(std::shared_ptr<Component> const &) {
  detach_from_window();
  if (this->search) {
    this->search->get_field()->remove_listener(this->field_listener);
    this->search->get_clear_button()->set_action({ });
  }
  this->search = nullptr;
  this->field_listener = { };
}

void SearchFieldUI::attach_to_window() {
  if (not this->search) {
    return;
  }
  auto window = this->search->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<SearchField> { std::static_pointer_cast<SearchField>(this->search->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void SearchFieldUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void SearchFieldUI::key_pressed(KeyEvent &e) {
  if (this->search and e.get_key_code() == KeyEvent::VK_ESCAPE) {
    this->search->clear();
    e.consume();
  }
}

void SearchFieldUI::text_changed(ChangeEvent &) {
  if (this->search) {
    this->search->text_changed();
  }
}

}
