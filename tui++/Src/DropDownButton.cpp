#include <tui++/DropDownButton.h>

#include <tui++/lookandfeel/DropDownButtonUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui {

DropDownButton::DropDownButton() :
    Button("") {
}

void DropDownButton::init() {
  base::init();
  // The combo owns the focus; the arrow must never take it. This runs from
  // init, where the component is already owned by its shared_ptr (set_focusable
  // asks the focus manager to forget it).
  set_focusable(false);
}

std::shared_ptr<laf::DropDownButtonUI> DropDownButton::get_ui() const {
  return std::static_pointer_cast<laf::DropDownButtonUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> DropDownButton::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
