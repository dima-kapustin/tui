#pragma once

#include <tui++/lookandfeel/ButtonUI.h>

namespace tui::laf {

// The drop-down arrow of a ComboBox. It derives from ButtonUI so the button's
// get_ui() stays type-safe, but installs none of the button's listeners, action
// maps or border: the combo owns the toggle. The face is the combo's control
// color; the arrow inverts while the dropdown is open.
class DropDownButtonUI: public ButtonUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
