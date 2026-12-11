#include <tui++/SearchField.h>

#include <tui++/BoxLayout.h>
#include <tui++/IconButton.h>
#include <tui++/TextField.h>
#include <tui++/Window.h>

namespace tui {

SearchField::SearchField(int columns) :
    columns(columns) {
  set_name("search field");
  set_layout(std::make_shared<BoxLayout>(this, BoxLayout::Axis::X));
}

void SearchField::init() {
  base::init();

  this->field = make_component<TextField>(this->columns);
  this->field->add_listener([this](ChangeEvent &) {
    text_changed();
  });
  add(this->field);

  // The clear affordance: one face cell, shown only while there is something
  // to clear.
  this->clear_button = make_component<IconButton>("\xC3\x97", 1);
  this->clear_button->set_visible(false);
  this->clear_button->set_action([this] {
    clear();
    this->field->request_focus(FocusEvent::Cause::ACTIVATION);
  });
  add(this->clear_button);
}

std::string const& SearchField::get_text() const {
  return this->field->get_text();
}

void SearchField::set_text(std::string_view text) {
  this->field->set_text(text);
}

void SearchField::clear() {
  set_text({});
}

void SearchField::set_placeholder(std::string_view placeholder) {
  this->field->set_placeholder(placeholder);
}

void SearchField::add_notify() {
  // Key events reach the window, not the focus owner, so the escape is caught
  // beside the field's own forwarder and only while the field holds the focus.
  if (auto window = get_containing_window()) {
    this->key_listener = [this](KeyEvent &e) {
      if (e.id == KeyEvent::KEY_PRESSED and not e.consumed and e.get_key_code() == KeyEvent::VK_ESCAPE
          and this->field->is_focus_owner()) {
        clear();
        e.consume();
      }
    };
    window->add_listener(this->key_listener);
  }
  base::add_notify();
}

void SearchField::remove_notify() {
  if (auto window = get_containing_window(); window and this->key_listener) {
    window->remove_listener(this->key_listener);
  }
  this->key_listener = { };
  base::remove_notify();
}

void SearchField::text_changed() {
  // The button's visibility is part of the change, so a ChangeEvent listener
  // sees the field and its affordance in the same state.
  this->clear_button->set_visible(not this->field->get_text().empty());
  fire_event<ChangeEvent>(shared_from_this());
}

}
