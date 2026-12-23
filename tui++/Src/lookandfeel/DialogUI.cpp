#include <tui++/lookandfeel/DialogUI.h>

#include <tui++/Button.h>
#include <tui++/Dialog.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/event/KeyEvent.h>

#include <utility>

namespace tui::laf {

DialogUI::~DialogUI() {
  detach_buttons();
}

void DialogUI::install_ui(std::shared_ptr<Component> const &c) {
  this->dialog = static_cast<Dialog *>(c.get());
  ComponentUI::install_ui(c);

  // A theme nests the dialog's overrides under Dialog { ... }: the scope lets
  // a Dialog block replace the window's keys for this dialog alone (a
  // Dialog.FlashColor over Window.FlashColor) while the dialog's own keys
  // stay reachable after the scope prefix.
  c->set_client_property(LookAndFeel::SCOPE_PROPERTY, std::string("Dialog"));

  // A window is opaque when it has a background color (Window::is_opaque);
  // installing one gives the dialog a face of its own instead of letting
  // the windows below show through it, which is what makes the shadow and
  // the dialog's own rectangle read as one surface.
  LookAndFeel::install_colors(c.get(), "Dialog.BackgroundColor", "Dialog.ForegroundColor");
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "Dialog.CornerRadius", 0));

  auto weak_component = std::weak_ptr<Component> { c };
  this->button_listener = forward_to_ui<DialogUI>(weak_component, &DialogUI::button_action);
  this->key_listener = forward_to_ui<DialogUI>(weak_component, &DialogUI::escape_pressed);
  c->add_listener(this->key_listener);
  sync_buttons();
}

void DialogUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  detach_buttons();
  if (this->dialog) {
    this->dialog->remove_listener(this->key_listener);
  }
  this->key_listener = { };
  this->button_listener = { };
  this->dialog = nullptr;
  ComponentUI::uninstall_ui(c);
}

void DialogUI::sync_buttons() {
  detach_buttons();
  if (not this->dialog) {
    return;
  }
  for (auto const &[standard, button] : this->dialog->buttons) {
    (void)standard;
    button->add_listener(this->button_listener);
    this->wired_buttons.push_back(button);
  }
}

void DialogUI::detach_buttons() {
  for (auto const &weak : this->wired_buttons) {
    if (auto button = weak.lock()) {
      button->remove_listener(this->button_listener);
    }
  }
  this->wired_buttons.clear();
}

void DialogUI::escape_pressed(KeyEvent &e) {
  if (not this->dialog or e.id != KeyEvent::KEY_PRESSED or e.get_key_code() != KeyEvent::VK_ESCAPE) {
    return;
  }
  auto cancel = this->dialog->get_cancel_button();
  if (cancel != Dialog::StandardButton::NONE) {
    this->dialog->finish(cancel);
    e.consume();
  }
}

void DialogUI::button_action(ActionEvent &e) {
  if (not this->dialog) {
    return;
  }
  for (auto const &[standard, button] : this->dialog->buttons) {
    if (button.get() == e.source.get()) {
      this->dialog->finish(standard);
      return;
    }
  }
}

}
