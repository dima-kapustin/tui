#pragma once

#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/event/MenuDragMouseEvent.h>
#include <tui++/event/PropertyChangeEvent.h>

#include <functional>

namespace tui {
class Icon;
class MenuSelectionManager;
}

namespace tui::laf {

class LazyActionMap;

class MenuItemUI: public ComponentUI {
  using base = ComponentUI;

  MenuItem *menu_item;
  std::shared_ptr<Icon> check_icon;
  std::shared_ptr<Icon> arrow_icon;

protected:
  MouseOveredListener mouse_overed_listener = std::bind(&MenuItemUI::mouse_overed, this, std::placeholders::_1);
  MousePressedListener mouse_pressed_listener = std::bind(&MenuItemUI::mouse_pressed, this, std::placeholders::_1);
  MousePressedListener mouse_released_listener = std::bind(&MenuItemUI::mouse_released, this, std::placeholders::_1);
  MenuDragMouseOveredListener menu_drag_mouse_overed_listener = std::bind(&MenuItemUI::menu_drag_mouse_overed, this, std::placeholders::_1);
  MenuDragMouseDraggedListener menu_drag_mouse_dragged_listener = std::bind(&MenuItemUI::menu_drag_mouse_dragged, this, std::placeholders::_1);
  MenuDragMousePressedListener menu_drag_mouse_released_listener = std::bind(&MenuItemUI::menu_drag_mouse_released, this, std::placeholders::_1);
  PropertyChangeListener property_change_listener = std::bind(&MenuItemUI::property_changed, this, std::placeholders::_1);

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

  std::vector<std::shared_ptr<MenuElement>> get_path() const;

protected:
  virtual std::string const& get_property_prefix() const;

  virtual void install_defaults();
  virtual void install_listeners();
  virtual void install_keyboard_actions();

  virtual void uninstall_listeners();
  virtual void uninstall_keyboard_actions();

  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

  // Colors of the hovered/selected menu text, from the theme's
  // "MenuItem.SelectionBackgroundColor" / "MenuItem.SelectionForegroundColor" keys
  // (with the system text-highlight colors as fallback).
  static Color get_selection_background(MenuItem const *item);
  static Color get_selection_foreground(MenuItem const *item);

  // The accelerator text of a menu item ("Ctrl+Z"), empty when it has none.
  static std::string accelerator_text(MenuItem const *item);

protected:
  virtual void mouse_pressed(MousePressEvent &e);
  virtual void mouse_released(MousePressEvent &e);
  virtual void mouse_overed(MouseOverEvent &e);
  virtual void menu_drag_mouse_released(MenuDragMouseEvent<MousePressEvent> &e);
  virtual void menu_drag_mouse_overed(MenuDragMouseEvent<MouseOverEvent> &e);
  virtual void menu_drag_mouse_dragged(MenuDragMouseEvent<MouseDragEvent> &e);
  virtual void property_changed(PropertyChangeEvent &e);

  virtual void install_lazy_action_map();

  void do_click(std::shared_ptr<MenuSelectionManager> const &manager);

  static void load_action_map(LazyActionMap &map);

private:
  // A press on a top-level menu's title dismissed its open pulldown: the
  // release that completes the click must not open it again.
  bool dismissed_on_press = false;

  void update_accelerator_binding();
  void update_check_icon();

  bool do_not_close_on_mouse_click() const;
};

}

