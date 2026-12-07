#pragma once

#include <tui++/PopupMenu.h>

#include <memory>

namespace tui {

namespace laf {
class ComboPopupUI;
}

class List;
class ScrollPane;

// The dropdown of a ComboBox: the popup container with a scrolling List
// inside. The popup keeps the menu's window behavior (invoker, dismissal,
// BECOMES_INVISIBLE) and the "ComboPopup" theme keys; the list owns the items,
// the highlighted row and the wheel scrolling.
class ComboPopup: public PopupMenu {
  using base = PopupMenu;

  std::shared_ptr<ScrollPane> scroll_pane;
  std::shared_ptr<List> list;

public:
  std::shared_ptr<laf::ComboPopupUI> get_ui() const;

  // The popup is a window of its own, outside the frame tree a live
  // look-and-feel switch walks: update the scroll pane's subtree here too.
  virtual void update_ui() override;

  std::shared_ptr<List> get_list() const {
    return this->list;
  }

protected:
  ComboPopup() = default;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  virtual void init() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;
};

}
