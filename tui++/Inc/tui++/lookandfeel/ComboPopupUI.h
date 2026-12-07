#pragma once

#include <tui++/lookandfeel/PopupMenuUI.h>

namespace tui::laf {

// The combo box's dropdown: PopupMenuUI under the "ComboPopup" theme keys, so
// a theme can style the dropdown independently of a standalone popup menu.
class ComboPopupUI: public PopupMenuUI {
protected:
  virtual std::string_view get_property_prefix() const override {
    return "ComboPopup";
  }
};

}
