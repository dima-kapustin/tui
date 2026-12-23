#pragma once

#include <tui++/lookandfeel/TextFieldUI.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>

#include <functional>
#include <memory>

namespace tui {
class PathField;
}

namespace tui::laf {

// The look and feel of a PathField: the TextField delegate plus the completion
// interactions -- the candidate list's pick, the field's change refresh and
// focus-lost dismissal, and the completion keys (Up/Down/Enter/Escape and the
// submit Enter) that run before the field's own keys. The field keeps its
// candidates, completion list, popup and filesystem lookup.
class PathFieldUI: public TextFieldUI {
  PathField *path_field = nullptr;
  ActionListener candidate_action_listener = std::bind(&PathFieldUI::candidate_action, this, std::placeholders::_1);
  ChangeListener change_listener = std::bind(&PathFieldUI::field_changed, this, std::placeholders::_1);
  std::function<void(FocusEvent &)> completion_focus_listener = std::bind(&PathFieldUI::completion_focus_changed, this, std::placeholders::_1);

public:
  virtual ~PathFieldUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  void key_pressed(KeyEvent &e) override;

private:
  void candidate_action(ActionEvent &e);
  void field_changed(ChangeEvent &e);
  void completion_focus_changed(FocusEvent &e);
};

}
