#include <tui++/SearchField.h>

#include <tui++/BoxLayout.h>
#include <tui++/IconButton.h>
#include <tui++/TextField.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SearchFieldUI.h>

namespace tui {

SearchField::SearchField(int columns) :
    columns(columns) {
  set_name("search field");
  set_layout(std::make_shared<BoxLayout>(this, BoxLayout::Axis::X));
}

void SearchField::init() {
  // Creating the children before base::init() lets the look-and-feel install
  // the field, button and window listeners from its install_ui hook.
  this->field = make_component<TextField>(this->columns);
  add(this->field);

  // The clear affordance: one face cell, shown only while there is something
  // to clear.
  this->clear_button = make_component<IconButton>("\xC3\x97", 1);
  this->clear_button->set_visible(false);
  add(this->clear_button);

  base::init();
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
  if (auto ui = get_ui()) {
    ui->attach_to_window();
  }
  base::add_notify();
}

void SearchField::remove_notify() {
  if (auto ui = get_ui()) {
    ui->detach_from_window();
  }
  base::remove_notify();
}

void SearchField::text_changed() {
  // The button's visibility is part of the change, so a ChangeEvent listener
  // sees the field and its affordance in the same state.
  this->clear_button->set_visible(not this->field->get_text().empty());
  fire_event<ChangeEvent>(shared_from_this());
}

std::shared_ptr<laf::SearchFieldUI> SearchField::get_ui() const {
  return std::static_pointer_cast<laf::SearchFieldUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> SearchField::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
