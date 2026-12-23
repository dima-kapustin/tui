#include <tui++/lookandfeel/MenuItemUI.h>
#include <tui++/ActionMap.h>
#include <tui++/ComponentInputMap.h>
#include <tui++/InputMap.h>
#include <tui++/lookandfeel/LazyActionMap.h>
#include <tui++/lookandfeel/MenuLayout.h>
#include <tui++/lookandfeel/Translations.h>
#include <tui++/lookandfeel/basic/ToggleIndicator.h>
#include <tui++/TextMetrics.h>
#include <tui++/CharIterator.h>

#include <tui++/Icon.h>
#include <tui++/Insets.h>
#include <tui++/KeyStroke.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/Menu.h>
#include <tui++/MenuItem.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/MenuSelectionManager.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/Symbols.h>

#include <cassert>

namespace tui::laf {
constexpr std::string PROPERTY_PREFIX = "MenuItem";
constexpr std::string CLICK = "do_click";

namespace {

// ASCII case folding for mnemonic matching: the mnemonic letter is the one
// the keyboard selects the item with, and the label is searched for it
// without regard to case ("Select All" with the mnemonic 'a' underlines the
// 'A' of "All").
constexpr char32_t fold_case(char32_t code) {
  return code >= 'A' and code <= 'Z' ? code - 'A' + 'a' : code;
}

// The cell of the mnemonic letter of `item`'s label (the letter the
// Alt+mnemonic / menu navigation keys select the item with), or nullopt when
// the item has no mnemonic or the label does not contain one. The cell
// carries the label's glyph, so the underline is drawn with the letter the
// label actually shows ("New" with mnemonic 'n' underlines 'N').
std::optional<std::pair<int, Char>> mnemonic_cell(MenuItem const *item, TextMetrics const *metrics, int margin_left) {
  auto mnemonic = item->get_mnemonic();
  if (mnemonic.get_code() == 0) {
    return std::nullopt;
  }

  auto text = displayed_text(*item, item->get_text());
  auto const wanted = fold_case(mnemonic.get_code());
  auto prefix = std::string { };
  for (auto it = to_chars(text), last = end(it); it != last; ++it) {
    auto glyph = *it;
    if (fold_case(glyph.get_code()) == wanted) {
      return std::pair { margin_left + metrics->get_width(prefix), glyph };
    }
    prefix.append(std::string_view(glyph));
  }
  return std::nullopt;
}

}

// The indicator a check/radio menu item paints, or NONE for a plain item.
// CheckBoxMenuItem and RadioButtonMenuItem expose no separate UI class;
// their look-and-feel prefix and indicator are keyed off the component type.
IndicatorKind menu_item_indicator(MenuItem const *item) {
  if (is_a<CheckBoxMenuItem>(item)) {
    return IndicatorKind::CHECKBOX;
  } else if (is_a<RadioButtonMenuItem>(item)) {
    return IndicatorKind::RADIO;
  }
  return IndicatorKind::NONE;
}

bool menu_check_column(MenuItem const *item) {
  // A top-level menu sits on the menu bar; its row has no indicator column.
  if (auto menu = dynamic_cast<Menu const*>(item); menu and menu->is_top_level_menu()) {
    return false;
  }

  auto parent = item->get_parent();
  if (not parent) {
    return false;
  }

  for (auto &&sibling : parent->get_components()) {
    if (auto other = std::dynamic_pointer_cast<MenuItem const>(sibling); other and menu_item_indicator(other.get()) != IndicatorKind::NONE) {
      return true;
    }
  }
  return false;
}

// The submenu a row opens: a Menu sitting in a popup (not on the menu bar),
// or null for plain rows and top-level menus.
Menu const* submenu_row(MenuItem const *item) {
  if (auto menu = dynamic_cast<Menu const*>(item); menu and not menu->is_top_level_menu()) {
    return menu;
  }
  return nullptr;
}

// The glyph a submenu row draws at its right edge (a nested Menu inside a
// popup). Top-level menu bar menus have no arrow. U+25B8 is the small filled
// triangle both Consolas and Cascadia Code carry; the medium U+23F5 is in
// neither (boxed question mark / rectangle), and the large U+25B6/U+25C0 are
// missing from Consolas too.
Char const& submenu_arrow() {
  return Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK;
}

// The width of the submenu arrow plus the gap to the label, in the screen's
// units.
int submenu_arrow_width(TextMetrics const *metrics) {
  return metrics->get_char_width(submenu_arrow().get_code()) + metrics->get_char_width(char32_t('M'));
}

bool is_submenu_row(MenuItem const *item) {
  return submenu_row(item) != nullptr;
}

// Closes every submenu of `parent` popup whose row is not `keep_open` (null
// closes them all). Hovering another row of the popup dismisses the open
// submenu, exactly like hovering another top-level menu switches its popup.
void close_sibling_submenus(std::shared_ptr<Component> const &parent, Menu const *keep_open) {
  if (not parent) {
    return;
  }
  for (auto &&sibling : parent->get_components()) {
    if (auto other = std::dynamic_pointer_cast<Menu>(sibling); other and other.get() != keep_open and other->is_popup_menu_visible()) {
      other->set_popup_menu_visible(false);
    }
  }
}

std::string const& MenuItemUI::get_property_prefix() const {
  return PROPERTY_PREFIX;
}

std::string MenuItemUI::accelerator_text(MenuItem const *item) {
  if (auto const &accelerator = item->get_accelerator()) {
    return to_string(accelerator.value());
  }
  return { };
}

void MenuItemUI::install_ui(std::shared_ptr<Component> const &c) {
  this->menu_item = std::static_pointer_cast<MenuItem>(c).get();

  install_defaults();
  install_listeners();
  install_keyboard_actions();
}

void MenuItemUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  uninstall_keyboard_actions();
  uninstall_listeners();
}

void MenuItemUI::install_defaults() {
  auto const &property_prefix = get_property_prefix();

  LookAndFeel::install(this->menu_item, "Opaque", LookAndFeel::get<bool>(property_prefix + ".Opaque", true));
  LookAndFeel::install(this->menu_item, "IconTextGap", 4U);
  LookAndFeel::install_border(this->menu_item, property_prefix + ".Border");
  LookAndFeel::install_colors(this->menu_item, property_prefix + ".BackgroundColor", property_prefix + ".ForegroundColor");

  if (not this->arrow_icon or is_theme_resource(this->arrow_icon)) {
    this->arrow_icon = LookAndFeel::get_icon(property_prefix + ".ArrowIcon");
  }
  update_check_icon();
}

void MenuItemUI::install_listeners() {
  auto weak_component = this->menu_item->weak_from_this();
  this->mouse_overed_listener = forward_to_ui<MenuItemUI>(weak_component, &MenuItemUI::mouse_overed);
  this->mouse_pressed_listener = forward_to_ui<MenuItemUI>(weak_component, &MenuItemUI::mouse_pressed);
  this->mouse_released_listener = forward_to_ui<MenuItemUI>(weak_component, &MenuItemUI::mouse_released);
  this->menu_drag_mouse_overed_listener = forward_to_ui<MenuItemUI>(weak_component, &MenuItemUI::menu_drag_mouse_overed);
  this->menu_drag_mouse_dragged_listener = forward_to_ui<MenuItemUI>(weak_component, &MenuItemUI::menu_drag_mouse_dragged);
  this->menu_drag_mouse_released_listener = forward_to_ui<MenuItemUI>(weak_component, &MenuItemUI::menu_drag_mouse_released);
  this->property_change_listener = forward_to_ui<MenuItemUI>(weak_component, &MenuItemUI::property_changed);
  this->menu_item->add_listener(this->mouse_overed_listener);
  this->menu_item->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->menu_item->add_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
  this->menu_item->add_listener(this->menu_drag_mouse_overed_listener);
  this->menu_item->add_listener(this->menu_drag_mouse_dragged_listener);
  this->menu_item->add_listener(this->menu_drag_mouse_released_listener);
  // For the accelerator alone: a listener for every property would be told
  // about each change under the wildcard name, which cannot be told apart
  // from the property it is about.
  this->menu_item->add_property_change_listener("accelerator", this->property_change_listener);
}

void MenuItemUI::uninstall_listeners() {
  this->menu_item->remove_property_change_listener("accelerator", this->property_change_listener);
  this->menu_item->remove_listener(this->menu_drag_mouse_released_listener);
  this->menu_item->remove_listener(this->menu_drag_mouse_dragged_listener);
  this->menu_item->remove_listener(this->menu_drag_mouse_overed_listener);
  this->menu_item->remove_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
  this->menu_item->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->menu_item->remove_listener(this->mouse_overed_listener);
}

void MenuItemUI::install_keyboard_actions() {
  install_lazy_action_map();
  update_accelerator_binding();
}

void MenuItemUI::install_lazy_action_map() {
  auto property_name = get_property_prefix() + ".ActionMap";
  auto action_map = LookAndFeel::get<std::shared_ptr<ActionMap>>(property_name);
  if (not action_map) {
    action_map = LookAndFeel::make_theme_resource<LazyActionMap>(load_action_map);
    LookAndFeel::put(property_name, action_map);
  }
  LookAndFeel::replace_action_map(this->menu_item, action_map);
}

void MenuItemUI::load_action_map(LazyActionMap &map) {
  map.emplace(CLICK, [](ActionEvent &e) {
    MenuSelectionManager::single->clear_selected_path();
    std::static_pointer_cast<MenuItem>(e.source)->do_click();
  });
}

void MenuItemUI::update_accelerator_binding() {
  auto window_input_map = LookAndFeel::get_input_map(this->menu_item, Component::WHEN_IN_FOCUSED_WINDOW);
  if (window_input_map) {
    window_input_map->clear();
  }

  if (auto accelerator = this->menu_item->get_accelerator(); accelerator and not accelerator_text(this->menu_item).empty()) {
    if (not window_input_map) {
      window_input_map = LookAndFeel::make_theme_resource<ComponentInputMap>(this->menu_item);
    }

    window_input_map->emplace(accelerator.value(), CLICK);
  }

  // Install the map even when it was already in place: replacing it is what
  // moves the binding into the KeyboardManager's stroke registry, so the
  // stroke an earlier accelerator had is dropped.
  if (window_input_map) {
    LookAndFeel::replace_input_map(this->menu_item, Component::WHEN_IN_FOCUSED_WINDOW, window_input_map);
  }
}

void MenuItemUI::update_check_icon() {
  auto const &property_prefix = get_property_prefix();
  if (not this->check_icon or is_theme_resource(this->check_icon)) {
    this->check_icon = LookAndFeel::get_icon(property_prefix + ".CheckIcon");
  }
}

void MenuItemUI::uninstall_keyboard_actions() {

}

std::vector<std::shared_ptr<MenuElement>> MenuItemUI::get_path() const {
  auto &&manager = MenuSelectionManager::single;
  auto &&old_path = manager->get_selected_path();
  if (old_path.empty()) {
    return {};
  }

  auto new_path = std::vector<std::shared_ptr<MenuElement>> { };

  auto &&parent = this->menu_item->get_parent();
  if (old_path.back()->get_component() == parent) {
    // The parent popup menu is the last so far
    new_path.reserve(old_path.size() + 1);
    std::copy(old_path.begin(), old_path.end(), std::back_inserter(new_path));
  } else {
    // A sibling menuitem is the current selection
    //
    //  This probably needs to handle 'exit submenu into
    // a menu item.  Search backwards along the current
    // selection until you find the parent popup menu,
    // then copy up to that and add yourself...
    auto j = int(old_path.size() - 1);
    for (; j >= 0; j--) {
      if (old_path[j]->get_component() == parent)
        break;
    }

    new_path.reserve(j + 2);
    std::copy_n(old_path.begin(), j + 1, std::back_inserter(new_path));
  }
  // Share the existing ownership of the item -- never wrap its raw pointer
  // in a NEW shared_ptr: that would give the item a second, independent
  // owner and hijack its enable_shared_from_this (the next shared_from_this
  // on the item would then throw bad_weak_ptr once the transient owner is
  // gone, and the transient could delete the item out from under the popup).
  new_path.emplace_back(std::static_pointer_cast<MenuItem>(this->menu_item->shared_from_this()));
  return new_path;
}

void MenuItemUI::mouse_pressed(MousePressEvent &e) {
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  auto menu = dynamic_cast<Menu*>(this->menu_item);
  if (not menu or not menu->is_top_level_menu()) {
    return;
  }

  this->dismissed_on_press = false;
  if (menu->is_popup_menu_visible()) {
    // A press on the open menu's title dismisses the pulldown. Clearing the
    // selection path hides it and drops the row highlight; the title under
    // the pointer takes the highlight back. dismissed_on_press keeps the
    // release that completes this click from opening it again.
    this->dismissed_on_press = true;
    MenuSelectionManager::single->clear_selected_path();
    menu->set_popup_menu_visible(false);
    menu->set_armed(true);
    menu->repaint();
    e.consume();
  }
}

void MenuItemUI::mouse_released(MousePressEvent &e) {
  // Only the left button picks a row: the right button's release is the tail
  // of the popup trigger (a context menu over a menu, or a click on a menu
  // row that was not meant as a pick).
  if (this->menu_item->is_enabled() and e.button == MouseEvent::LEFT_BUTTON) {
    auto &&p = e.point;
    if (p.x >= 0 and p.x < this->menu_item->get_width() and //
        p.y >= 0 and p.y < this->menu_item->get_height()) {
      // A click on a top-level menu toggles its pulldown: the press already
      // dismissed an open one, so a release that did not dismiss opens it
      // here (closing the other menus of the bar); a release after such a
      // dismissal only keeps the title highlighted.
      if (auto menu = dynamic_cast<Menu*>(this->menu_item); menu and menu->is_top_level_menu()) {
        auto dismissed = this->dismissed_on_press;
        this->dismissed_on_press = false;
        if (not dismissed and not menu->is_popup_menu_visible()) {
          if (auto parent = menu->get_parent()) {
            for (auto &&sibling : parent->get_components()) {
              if (auto other = std::dynamic_pointer_cast<Menu>(sibling); other and other.get() != menu and other->is_popup_menu_visible()) {
                other->set_popup_menu_visible(false);
              }
            }
          }
          menu->set_popup_menu_visible(true);
        }
        menu->set_armed(true);
        menu->repaint();
        e.consume();
        return;
      }

      // A click on a submenu row opens its popup (a click never "activates"
      // the row, which is why menus have no action of their own). The hover
      // already opened it in the common case; opening is idempotent, so a
      // click simply confirms the open submenu.
      if (auto submenu = const_cast<Menu*>(submenu_row(this->menu_item))) {
        close_sibling_submenus(this->menu_item->get_parent(), submenu);
        submenu->set_popup_menu_visible(true);
        return;
      }
      do_click(MenuSelectionManager::single);
    } else {
      MenuSelectionManager::single->process_mouse_event(e);
    }
  }
}

void MenuItemUI::mouse_overed(MouseOverEvent &e) {
  if (e.modifiers & (InputEvent::LEFT_BUTTON_DOWN | InputEvent::MIDDLE_BUTTON_DOWN | InputEvent::RIGHT_BUTTON_DOWN)) {
    return;
  }

  // Hover highlight: the menu/menu item under the mouse is armed, so the
  // look-and-feel paints it selected. This covers items of popups a program
  // opened directly, which are not part of the MenuSelectionManager's
  // selection path.
  auto entered = e.id == MouseOverEvent::MOUSE_ENTERED;
  if (this->menu_item->is_armed() != entered) {
    this->menu_item->set_armed(entered);
    this->menu_item->repaint();
  }

  auto &&manager = MenuSelectionManager::single;
  if (entered) {
    // A hover on another top-level menu switches an open pulldown to it. The
    // open popup has to be found -- and closed -- before the selection path
    // replacement below: replacing the path takes the popup off it and hides
    // it, so the sibling would look closed already by the time the switch was
    // decided.
    auto top_level = dynamic_cast<Menu*>(this->menu_item);
    auto switch_popup = false;
    if (top_level and top_level->is_top_level_menu()) {
      if (auto parent = top_level->get_parent()) {
        for (auto &&sibling : parent->get_components()) {
          if (auto other = std::dynamic_pointer_cast<Menu>(sibling); other and other.get() != top_level and other->is_popup_menu_visible()) {
            switch_popup = true;
            other->set_popup_menu_visible(false);
          }
        }
      }
    }

    manager->set_selected_path(get_path());

    // Hovering a row of a popup dismisses the popup of any other submenu row
    // of the same popup.
    if (auto parent = this->menu_item->get_parent(); is_a<PopupMenu>(parent.get())) {
      close_sibling_submenus(parent, submenu_row(this->menu_item));
    }

    // Hovering a submenu row opens its popup.
    if (auto submenu = const_cast<Menu*>(submenu_row(this->menu_item))) {
      submenu->set_popup_menu_visible(true);
    }

    // A popup of the bar was open: the switch above closed it, and the
    // hovered menu's popup opens in its place. With none open the hover only
    // highlighted the menu.
    if (switch_popup) {
      top_level->set_popup_menu_visible(true);
    }
  } else {
    auto &&path = manager->get_selected_path();
    if (path.size() > 1 and path.back().get() == this->menu_item) {
      auto new_path = std::vector(path.begin(), std::next(path.begin(), path.size() - 1));
      manager->set_selected_path(new_path);
    }
  }
}

void MenuItemUI::menu_drag_mouse_released(MenuDragMouseEvent<MousePressEvent> &e) {

}

void MenuItemUI::menu_drag_mouse_overed(MenuDragMouseEvent<MouseOverEvent> &e) {

}

void MenuItemUI::menu_drag_mouse_dragged(MenuDragMouseEvent<MouseDragEvent> &e) {

}

void MenuItemUI::property_changed(PropertyChangeEvent &e) {
  // An accelerator set after the UI was installed (MenuItem::set_accelerator
  // repaints and revalidates) must be reflected in the window input map.
  if (e.property_name == "accelerator") {
    update_accelerator_binding();
  }
}

bool MenuItemUI::do_not_close_on_mouse_click() const {
  if (is_a<CheckBoxMenuItem>(this->menu_item)) {
    constexpr auto property = "CheckBoxMenuItem.DoNotCloseOnMouseClick";
    return LookAndFeel::get<bool>(this->menu_item, property);
  } else if (is_a<RadioButtonMenuItem>(this->menu_item)) {
    constexpr auto property = "RadioButtonMenuItem.DoNotCloseOnMouseClick";
    return LookAndFeel::get<bool>(this->menu_item, property);
  }
  return false;
}

void MenuItemUI::do_click(std::shared_ptr<MenuSelectionManager> const &manager) {
  if (not do_not_close_on_mouse_click()) {
    (manager ? manager : MenuSelectionManager::single)->clear_selected_path();
  }

  this->menu_item->do_click(std::chrono::milliseconds::zero());
}

std::optional<Dimension> MenuItemUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  assert(this->menu_item == std::dynamic_pointer_cast<const MenuItem>(c).get());
  if (auto menu = std::dynamic_pointer_cast<Menu>(this->menu_item->get_parent())) {
    if (auto menu_layout = std::dynamic_pointer_cast<MenuLayout>(menu->get_layout())) {
      return menu_layout->get_preferred_size(this->menu_item);
    }
  }
  auto text = displayed_text(*this->menu_item, this->menu_item->get_text());
  auto metrics = screen.get_text_metrics();
  auto width = text.empty() ? 0 : metrics->get_width(text);
  auto margin = LookAndFeel::get<Insets>("MenuItem.Margin", Insets { 0, 1, 0, 1 });
  // The accelerator of an item of a popup shares the row: its width widens
  // the item's preferred size, so the popup (whose width is the widest
  // row's) leaves room for the right-aligned column.
  auto gap = LookAndFeel::get<int>("MenuItem.IconTextGap", 4);
  if (auto accelerator = accelerator_text(this->menu_item); not accelerator.empty()) {
    width += gap + metrics->get_width(accelerator);
  }
  // The indicator column of a popup that holds check/radio items is reserved
  // on every row (see paint), so the popup's width leaves room for it.
  if (menu_check_column(this->menu_item)) {
    width += indicator_column_width(*metrics);
  }
  // A submenu row reserves its arrow at the right edge.
  if (is_submenu_row(this->menu_item)) {
    width += submenu_arrow_width(metrics.get());
  }
  auto insets = this->menu_item->get_insets();
  return Dimension { width + margin.left + margin.right + insets.left + insets.right,
                     metrics->get_line_height() + insets.top + insets.bottom };
}

void MenuItemUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  assert(this->menu_item == std::dynamic_pointer_cast<const MenuItem>(c).get());

  // The hovered/selected menu text is painted on the selection colors.
  if (this->menu_item->is_armed()) {
    g.set_background_color(get_selection_background(this->menu_item));
    // Set the foreground before the fill: the cells the fill writes (the
    // margins and the icon-text gap) carry the current foreground, so without
    // this they keep the item's default foreground and the row's stored
    // foreground alternates white/black/white across the highlight. The delta
    // emitter then pays for an SGR sequence at every boundary even though the
    // space cells look identical either way.
    g.set_foreground_color(get_selection_foreground(this->menu_item));
    g.fill_rect(0, 0, this->menu_item->get_width(), this->menu_item->get_height());
  }

  // A disabled row paints like a disabled button: its label, indicator and
  // accelerator take the theme's disabled colour. The menu system skips the
  // row, so it is not focusable either.
  if (not this->menu_item->is_enabled()) {
    if (auto color = LookAndFeel::get<std::optional<Color>>(this->menu_item, "MenuItem.DisabledForegroundColor")) {
      g.set_foreground_color(*color);
    }
  }

  auto margin = LookAndFeel::get<Insets>("MenuItem.Margin", Insets { 0, 1, 0, 1 });
  auto metrics = screen.get_text_metrics();
  auto label = displayed_text(*this->menu_item, this->menu_item->get_text());

  // The row's border insets stand outside the margin; every cell the item
  // draws sits inside both.
  auto insets = this->menu_item->get_insets();
  auto left = insets.left + margin.left;
  auto top = insets.top + margin.top;
  auto right = margin.right + insets.right;

  // A popup that holds a check/radio item gives every row an indicator
  // column in front of the label, so all labels (and the selected check
  // marks) line up.
  auto indicator = menu_item_indicator(this->menu_item);
  auto column = menu_check_column(this->menu_item);
  auto label_x = left + (column ? indicator_column_width(*metrics) : 0);
  if (indicator != IndicatorKind::NONE) {
    paint_indicator(g, *metrics, indicator, left, top, this->menu_item->is_selected());
  }

  g.draw_string(label, label_x, top);

  // The mnemonic letter marks the key that selects the item once the menu
  // bar is on the keyboard: Alt+mnemonic opens a top-level menu, a plain
  // letter picks the item of an open popup. It is drawn bold with a single
  // underline: the bold letter makes the shortcut key stand out even where
  // the terminal renders a thin underline, and SGR 1;4 is understood
  // everywhere.
  if (auto cell = mnemonic_cell(this->menu_item, screen.get_text_metrics().get(), label_x);
      cell and cell->first >= label_x and cell->first < this->menu_item->get_width() - right) {
    g.draw_char(cell->second, cell->first, top, Attribute::BOLD | Attribute::UNDERLINE);
  }

  // The accelerator ("Ctrl+Z") is right-aligned in the row. The rows of a
  // popup share its width, so the right edges line up into one column. The
  // shortcut column has its own theme colour in the normal state; a selected
  // row keeps the selection face and a disabled row the disabled colour.
  auto text = accelerator_text(this->menu_item);
  if (not text.empty() and this->menu_item->get_width() > 0) {
    auto metrics = screen.get_text_metrics();
    auto x = this->menu_item->get_width() - right - metrics->get_width(text);
    // Never draw the accelerator over the title (a row that narrow would
    // only happen with a manual size; the layout reserves the room).
    auto title_width = label.empty() ? 0 : metrics->get_width(label);
    if (x >= label_x + title_width) {
      auto previous = g.get_foreground_color();
      if (this->menu_item->is_enabled() and not this->menu_item->is_armed()) {
        if (auto color = LookAndFeel::get<std::optional<Color>>(this->menu_item, "MenuItem.AcceleratorForegroundColor")) {
          g.set_foreground_color(*color);
        }
      }
      g.draw_string(text, x, top);
      g.set_foreground_color(previous);
    }
  }

  // The arrow of a submenu row (a nested Menu), right-aligned like the
  // accelerator column; the row's preferred size reserves it.
  if (is_submenu_row(this->menu_item) and this->menu_item->get_width() > 0) {
    auto arrow = submenu_arrow();
    auto arrow_w = metrics->get_char_width(arrow.get_code());
    auto x = this->menu_item->get_width() - right - arrow_w;
    auto title_width = label.empty() ? 0 : metrics->get_width(label);
    if (x >= label_x + title_width) {
      g.draw_char(arrow, x, top);
    }
  }
}

Color MenuItemUI::get_selection_background(MenuItem const *item) {
  return LookAndFeel::get<Color>(item, "MenuItem.SelectionBackgroundColor", Color { 0, 0, 128 });
}

Color MenuItemUI::get_selection_foreground(MenuItem const *item) {
  return LookAndFeel::get<Color>(item, "MenuItem.SelectionForegroundColor", Color { WHITE_COLOR });
}

}
