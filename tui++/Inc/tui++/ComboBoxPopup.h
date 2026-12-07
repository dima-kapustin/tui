#pragma once

#include <tui++/ComboBox.h>
#include <tui++/PopupMenu.h>

#include <memory>

namespace tui {

namespace laf {
class ComboBoxPopupUI;
}

class List;
class ScrollPane;

// The dropdown of a ComboBox: the popup container with a scrolling List
// inside. The popup keeps the menu's window behavior (invoker, dismissal,
// BECOMES_INVISIBLE) and the "Popup" theme keys; the list owns the items, the
// highlighted row and the wheel scrolling. A theme nests it under the combo:
// ComboBox { Popup { ... } }.
class ComboBox::Popup: public PopupMenu {
  using base = PopupMenu;

  std::shared_ptr<ScrollPane> scroll_pane;
  std::shared_ptr<List> list;

public:
  std::shared_ptr<laf::ComboBoxPopupUI> get_ui() const;

  // The popup is a window of its own, outside the frame tree a live
  // look-and-feel switch walks: update the scroll pane's subtree here too.
  virtual void update_ui() override;

  std::shared_ptr<List> get_list() const {
    return this->list;
  }

protected:
  Popup() = default;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  virtual void init() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;
};

}
