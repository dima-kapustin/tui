#include <tui++/ComboBoxPopup.h>

#include <tui++/BorderLayout.h>
#include <tui++/List.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/ScrollPane.h>
#include <tui++/lookandfeel/ComboBoxPopupUI.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui {

std::shared_ptr<laf::ComboBoxPopupUI> ComboBox::Popup::get_ui() const {
  return std::static_pointer_cast<laf::ComboBoxPopupUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> ComboBox::Popup::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void ComboBox::Popup::update_ui() {
  base::update_ui();
  if (this->scroll_pane) {
    laf::update_ui_tree(*this->scroll_pane);
  }
}

void ComboBox::Popup::init() {
  // A theme file nests the dropdown under the combo (ComboBox { Popup { ...
  // } }); the list inside inherits the scope through its ancestry.
  set_client_property(laf::LookAndFeel::SCOPE_PROPERTY, std::string("ComboBox.Popup"));

  // The dropdown is a scrolling list, not a column of menu items: a fill
  // layout gives the scroll pane the popup's whole inner area (PopupMenuUI
  // leaves an existing layout alone).
  set_layout(std::make_shared<BorderLayout>());
  this->list = make_component<List>();
  // The combo owns the keys while the dropdown is open; the list is the
  // pointer target only.
  this->list->set_focusable(false);
  // The dropdown highlights one row at a time; the combo owns the pick.
  this->list->get_selection_model()->set_selection_mode(ListSelectionModel::SINGLE_SELECTION);
  this->scroll_pane = make_component<ScrollPane>();
  // The vertical bar is the dropdown's scroll affordance: it shows its arrows
  // and thumb whenever the list is taller than the maximum row count.
  this->scroll_pane->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED);
  this->scroll_pane->set_horizontal_scroll_bar_policy(ScrollPane::HORIZONTAL_SCROLLBAR_NEVER);
  this->scroll_pane->set_viewport_view(this->list);
  add(this->scroll_pane, BorderLayout::CENTER);
  base::init();
}

}
