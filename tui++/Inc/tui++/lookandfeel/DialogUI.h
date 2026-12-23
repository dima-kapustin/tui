#pragma once

#include <tui++/event/ActionEvent.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <functional>
#include <memory>
#include <vector>

namespace tui {
class Button;
class Dialog;
class KeyEvent;
}

namespace tui::laf {

// The dialog's delegate: the dialog chrome the look-and-feel gives it -- an
// opaque face on the system control colors and the drop shadow the theme
// defines for dialogs (Window installs "Dialog.Shadow") -- and its
// interactions: Escape answers the cancel-like standard button and a click on
// a standard button finishes with that button's choice. The border belongs to
// the root pane, which owns the window decorations and insets the content with
// it.
class DialogUI: public ComponentUI {
  Dialog *dialog = nullptr;
  ActionListener button_listener;
  std::function<void(KeyEvent &)> key_listener;
  std::vector<std::weak_ptr<Button>> wired_buttons;

public:
  virtual ~DialogUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Wires the standard button row's ActionEvents to the dialog's finish; the
  // dialog calls this when set_buttons() rebuilds the row.
  void sync_buttons();

private:
  void detach_buttons();
  void escape_pressed(KeyEvent &e);
  void button_action(ActionEvent &e);
};

}
