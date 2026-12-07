#pragma once

#include <tui++/Button.h>

namespace tui {

namespace laf {
class DropDownButtonUI;
}

// The arrow button of a ComboBox. It is not focusable and installs no button
// behavior of its own; the combo toggles its dropdown from the button's press.
// The combo lays it out in the arrow strip at the right edge and installs it
// as a child.
class DropDownButton: public Button {
  using base = Button;

public:
  std::shared_ptr<laf::DropDownButtonUI> get_ui() const;

protected:
  DropDownButton();

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  virtual void init() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;
};

}
