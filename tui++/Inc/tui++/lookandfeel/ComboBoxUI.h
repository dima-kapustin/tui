#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui {
class ComboBox;
}

namespace tui::laf {

// The look of a ComboBox: it paints the field's face and, while the combo is
// not editable, the selected item's text. The editable field and the
// drop-down arrow are child components that paint themselves (see TextField
// and DropDownButton), and the dropdown is a ComboBox::Popup.
class ComboBoxUI: public ComponentUI {
  ComboBox *combo = nullptr;

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
