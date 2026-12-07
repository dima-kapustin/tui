#include <tui++/ToolTip.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/ToolTipUI.h>

namespace tui {

void ToolTip::set_tip_text(std::string const &text) {
  if (this->tip_text != text) {
    this->tip_text = text;
    revalidate();
    repaint();
  }
}

std::shared_ptr<laf::ToolTipUI> ToolTip::get_ui() const {
  return std::static_pointer_cast<laf::ToolTipUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> ToolTip::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
