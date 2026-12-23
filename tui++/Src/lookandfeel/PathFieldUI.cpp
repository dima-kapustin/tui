#include <tui++/lookandfeel/PathFieldUI.h>

#include <tui++/List.h>
#include <tui++/PathField.h>
#include <tui++/event/KeyEvent.h>

namespace tui::laf {

PathFieldUI::~PathFieldUI() = default;

void PathFieldUI::install_ui(std::shared_ptr<Component> const &c) {
  this->path_field = static_cast<PathField*>(c.get());
  TextFieldUI::install_ui(c);
  auto weak_component = std::weak_ptr<Component> { c };
  this->candidate_action_listener = forward_to_ui<PathFieldUI>(weak_component, &PathFieldUI::candidate_action);
  this->change_listener = forward_to_ui<PathFieldUI>(weak_component, &PathFieldUI::field_changed);
  this->completion_focus_listener = forward_to_ui<PathFieldUI>(weak_component, &PathFieldUI::completion_focus_changed);
  if (this->path_field->candidate_list) {
    this->path_field->candidate_list->add_listener(this->candidate_action_listener);
  }
  this->path_field->add_listener(this->change_listener);
  this->path_field->add_listener(this->completion_focus_listener);
}

void PathFieldUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  if (this->path_field) {
    this->path_field->remove_listener(this->completion_focus_listener);
    this->path_field->remove_listener(this->change_listener);
    if (this->path_field->candidate_list) {
      this->path_field->candidate_list->remove_listener(this->candidate_action_listener);
    }
  }
  TextFieldUI::uninstall_ui(c);
  this->path_field = nullptr;
}

void PathFieldUI::key_pressed(KeyEvent &e) {
  auto *field = this->path_field;
  if (field and e.id == KeyEvent::KEY_PRESSED and not e.consumed) {
    if (field->completion_open) {
      switch (e.get_key_code()) {
      case KeyEvent::VK_ESCAPE:
        field->hide_completion();
        e.consume();
        return;
      case KeyEvent::VK_UP:
        field->move_completion(-1);
        e.consume();
        return;
      case KeyEvent::VK_DOWN:
        field->move_completion(1);
        e.consume();
        return;
      case KeyEvent::VK_ENTER:
        if (auto index = field->candidate_list->get_selected_index()) {
          field->choose(*index);
          e.consume();
          return;
        }
        break;
      default:
        break;
      }
    }
    if (e.get_key_code() == KeyEvent::VK_ENTER and field->submit_handler) {
      field->submit_handler(field->get_path());
      e.consume();
      return;
    }
  }
  TextFieldUI::key_pressed(e);
}

void PathFieldUI::candidate_action(ActionEvent &) {
  if (this->path_field and this->path_field->candidate_list) {
    if (auto index = this->path_field->candidate_list->get_selected_index()) {
      this->path_field->choose(*index);
    }
  }
}

void PathFieldUI::field_changed(ChangeEvent &) {
  if (this->path_field and not this->path_field->applying and this->path_field->is_focus_owner()) {
    this->path_field->refresh_completion();
  }
}

void PathFieldUI::completion_focus_changed(FocusEvent &e) {
  if (this->path_field and e.id == FocusEvent::FOCUS_LOST) {
    this->path_field->hide_completion();
  }
}

}
