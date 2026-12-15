#include <tui++/MenuItem.h>

#include <tui++/event/MenuKeyEvent.h>
#include <tui++/event/MenuDragMouseEvent.h>

#include <tui++/lookandfeel/MenuItemUI.h>

namespace tui {
std::shared_ptr<laf::MenuItemUI> MenuItem::get_ui() const {
  return std::static_pointer_cast<laf::MenuItemUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> MenuItem::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void MenuItem::process_mouse_event(MouseEvent &e, std::vector<std::shared_ptr<MenuElement>> const &path, std::shared_ptr<MenuSelectionManager> const &manager) {
  switch (e.id) {
  case MousePressEvent::MOUSE_RELEASED: {
    auto menu_event = MenuDragMouseEvent<MousePressEvent> { static_cast<MousePressEvent&>(e), path, manager };
    process_event(menu_event);
    break;
  }
  case MouseOverEvent::MOUSE_ENTERED:
  case MouseOverEvent::MOUSE_EXITED: {
    auto menu_event = MenuDragMouseEvent<MouseOverEvent> { static_cast<MouseOverEvent&>(e), path, manager };
    process_event(menu_event);
    break;
  }
  case MouseDragEvent::MOUSE_DRAGGED: {
    auto menu_event = MenuDragMouseEvent<MouseDragEvent> { static_cast<MouseDragEvent&>(e), path, manager };
    process_event(menu_event);
    break;
  }
  }
}

void MenuItem::process_key_event(KeyEvent &e, std::vector<std::shared_ptr<MenuElement>> const &path, std::shared_ptr<MenuSelectionManager> const &manager) {
  auto menu_event = MenuKeyEvent { e, path, manager };
  process_event(menu_event);
  if (menu_event.consumed) {
    e.consume();
  }
}

void MenuItem::process_event(MenuKeyEvent &e) {
  base::process_event(e);
}

void MenuItem::process_event(MenuDragMouseEvent<MousePressEvent> &e) {
  if (this->is_mouse_dragged) {
    base::process_event(e);
  }
}

void MenuItem::process_event(MenuDragMouseEvent<MouseDragEvent> &e) {
  this->is_mouse_dragged = true;
  base::process_event(e);
}

void MenuItem::process_event(MenuDragMouseEvent<MouseOverEvent> &e) {
  this->is_mouse_dragged = false;
  base::process_event(e);
}

void MenuItem::menu_selection_changed(bool is_included) {
  // The item repaints whenever its place in the selection path changes.
  // Dropping an item from the path un-arms it without a mouse event (opening a
  // popup replaces the whole path, closing one clears it), so the armed
  // highlight has to be erased here -- a later MOUSE_EXITED sees is_armed()
  // already false and repaints nothing, leaving the stale highlight painted
  // until the region is repainted for another reason.
  if (is_armed() != is_included) {
    set_armed(is_included);
    repaint();
  }
}

void MenuItem::do_click(std::chrono::milliseconds const &press_time) {
  base::do_click(press_time);

  // The press animation un-armed the row, but the pick need not have taken
  // the popup down with it: a row that is still on the screen (a check box
  // item whose menu stays open, a row the keyboard activated into an open
  // popup) keeps its highlight under the pointer. A row whose pick dismissed
  // its popup is not showing anymore, and stays unarmed with it.
  if (is_showing()) {
    set_armed(true);
  }
}

std::vector<std::shared_ptr<MenuElement>> MenuItem::get_sub_elements() const {
  return {};
}

std::shared_ptr<Component> MenuItem::get_component() const {
  return const_cast<MenuItem*>(this)->shared_from_this();
}

void MenuItem::init() {
  set_focus_painted(false);
  set_border_painted(false);
  set_horizontal_text_position(HorizontalTextPosition::TRAILING);
  set_horizontal_alignment(HorizontalAlignment::LEADING);
  init_focusability();
  update_ui();
}

void MenuItem::init_focusability() {
  set_focusable(false);
}

void MenuItem::process_event(FocusEvent &e) {
  if (e.id == FocusEvent::FOCUS_LOST) {
    if (is_focus_painted()) {
      repaint();
    }
  }
  base::process_event(e);
}

void MenuItem::set_enabled(bool value) {
  // Disabling an item drops its armed state: a disabled menu item is never
  // navigable.
  if (not value) {
    set_armed(false);
  }
  base::set_enabled(value);
}

void MenuItem::set_model(std::shared_ptr<ButtonModel> const &model) {
  base::set_model(model);
  model->make_menu_item();
}

void MenuItem::sync_accelerator() {
  auto accelerator = this->action->get_accelerator();
  if (accelerator.is_empty()) {
    if (get_accelerator()) {
      this->accelerator = std::nullopt;
      repaint();
      revalidate();
    }
  } else {
    set_accelerator(accelerator);
  }
}

void MenuItem::configure_properties_from_action() {
  base::configure_properties_from_action();
  sync_accelerator();
}

void MenuItem::action_property_changed(PropertyChangeEvent &e) {
  if (e.property_name == Action::ACCELERATOR) {
    sync_accelerator();
  } else {
    base::action_property_changed(e);
  }
}

}
