#pragma once

#include <tui++/lookandfeel/PopupMenuUI.h>

namespace tui::laf {

// The combo box's dropdown: PopupMenuUI under the "Popup" theme keys, so a
// theme can style it apart from a standalone popup menu and nest it under the
// combo (ComboBox { Popup { ... } }).
class ComboBoxPopupUI: public PopupMenuUI {
protected:
  virtual std::string_view get_property_prefix() const override {
    return "Popup";
  }
};

}
