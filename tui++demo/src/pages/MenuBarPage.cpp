// The menu-bar page: its own Demo and Edit menus exercise every item kind --
// plain items with accelerators, check box items, radio items in a ButtonGroup,
// the Scheme and Indent submenus and separators. Picking an item repaints the
// content panel in the next palette color. The host adds the global File,
// Look-and-Feel, Theme and Language menus, and a hover panel reports the
// component under the pointer.

#include "../DemoPage.h"
#include "Pages.h"

#include <tui++/Event.h>
#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/KeyStroke.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/PopupMenu.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/border/EmptyBorder.h>
#include <tui++/border/LineBorder.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>
#include <tui++/util/typeid.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {
namespace {

// Content palettes cycled by the menu items. The first entry reproduces the
// classic demo look (blue panel, heavy yellow border); the rest exist so a
// pick is visibly repainted on both backends.
struct Palette {
  Color fill;
  Color border;
};

constexpr Palette PALETTES[] = {
    { BLUE_COLOR, YELLOW_COLOR },
    { Color { 0x1B, 0x3B, 0x6F }, Color { 0xF4, 0xD0, 0x3F } },   // deep blue / gold
    { Color { 0x7B, 0x2C, 0xBF }, Color { 0xFF, 0xD6, 0x0A } },   // violet / amber
    { Color { 0x02, 0x3E, 0x8A }, Color { 0x90, 0xE0, 0xEF } },   // cobalt / ice
    { Color { 0x3D, 0x40, 0x5B }, Color { 0xE0, 0x7A, 0x5F } },   // slate / terracotta
    { Color { 0x38, 0x66, 0x41 }, Color { 0xF2, 0xE8, 0xCF } },   // pine / cream
};

// Mutable state shared by every menu action: the content panel the actions
// restyle, and the palette index they cycle through. The ButtonGroups of the
// demo's radio menu items live here too, so the groups outlive this build
// function (each radio's model holds only a weak reference to its group).
struct DemoState {
  std::shared_ptr<Panel> content;
  size_t palette_index = 0;
  std::shared_ptr<ButtonGroup> scheme_group;
  std::shared_ptr<ButtonGroup> indent_group;
  std::shared_ptr<EventListener<Event>> hover_tracker;
};

void apply_palette(const std::shared_ptr<DemoState> &state) {
  auto const &palette = PALETTES[state->palette_index % std::size(PALETTES)];
  state->content->set_background_color(palette.fill);
  state->content->set_border(std::make_shared<LineBorder>(Stroke::HEAVY, palette.border));
  state->content->repaint();
}

// Repaints the content in the next palette color and echoes the chosen menu
// item in the terminal title, so a pick is visible on both backends. `steps`
// lets neighbouring items land on different palettes.
void advance_palette(const std::shared_ptr<DemoState> &state, std::string_view item, size_t steps = 1) {
  state->palette_index = (state->palette_index + steps) % std::size(PALETTES);
  apply_palette(state);
  (void)item;
}

// Closes the popup chain `menu` hangs on: the walk climbs from `menu` (the
// menu a picked item belongs to, possibly a submenu row) to the top-level
// menu on the bar and hides its popup, which recursively dismisses every
// submenu popup below it -- one pick closes the whole chain.
// The popup is opened directly (not through the MenuSelectionManager), so a
// pick has to dismiss it explicitly. With a flat menu `menu` is already the
// top-level one, and this is the old one-popup close.
void dismiss_menu_chain(const std::shared_ptr<Menu> &menu) {
  auto top = menu;
  while (auto popup = std::dynamic_pointer_cast<PopupMenu>(top->get_parent())) {
    auto invoker = std::dynamic_pointer_cast<Menu>(popup->get_invoker());
    if (not invoker) {
      break;
    }
    top = invoker;
  }
  top->set_popup_menu_visible(false);
}

// Creates an item of `menu` that closes the item's popup chain before
// running `action`. The weak reference keeps the item from owning its menu.
// An optional `accelerator` is shown right-aligned in the popup's accelerator
// column.
std::shared_ptr<MenuItem> add_item(const std::shared_ptr<Menu> &menu, std::string text, char mnemonic, std::optional<KeyStroke> const &accelerator, std::function<void()> action) {
  auto item = mnemonic ? make_component<MenuItem>(std::move(text), Char { mnemonic }) : make_component<MenuItem>(std::move(text));
  if (accelerator) {
    item->set_accelerator(accelerator.value());
  }
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      dismiss_menu_chain(menu);
    }
    action();
  });
  menu->add(item);
  return item;
}

// Like add_item, for the check box menu items: picking the item toggles its
// check mark (the item keeps its state across picks), the popup chain still
// closes first, then `action` runs.
std::shared_ptr<CheckBoxMenuItem> add_check_item(const std::shared_ptr<Menu> &menu, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<CheckBoxMenuItem>(std::move(text), Char { mnemonic }) : make_component<CheckBoxMenuItem>(std::move(text));
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      dismiss_menu_chain(menu);
    }
    action();
  });
  menu->add(item);
  return item;
}

// Like add_item, for the radio menu items: `group` keeps the members mutually
// exclusive, so picking one checks it and unchecks the current member of the
// group.
std::shared_ptr<RadioButtonMenuItem> add_radio_item(const std::shared_ptr<Menu> &menu, const std::shared_ptr<ButtonGroup> &group, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<RadioButtonMenuItem>(std::move(text), Char { mnemonic }) : make_component<RadioButtonMenuItem>(std::move(text));
  group->add(item);
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      dismiss_menu_chain(menu);
    }
    action();
  });
  menu->add(item);
  return item;
}

// Diagnostic state shared by the hover tracker and the status panel.
struct HoverInfo {
  std::shared_ptr<Component> component;
  bool has_component = false;
  Point pointer { };
};

// Bottom status panel that reports the component currently under the mouse
// (its demangled type, name and id), its bounds, and the pointer position.
class HoverPanel: public Component {
  std::shared_ptr<HoverInfo> info;

  // Everything paint() draws, as one comparable string (the hovered
  // component's type, name and address, its showing state and bounds, and the
  // pointer position). update_if_changed() repaints only when this changes.
  std::string content_key() const {
    auto key = std::string { };
    if (this->info->has_component and this->info->component) {
      auto c = this->info->component;
      auto const &component = *c;
      key = std::to_string(typeid(component));
      key += '|';
      key += c->get_name();
      key += '|';
      key += std::to_string(reinterpret_cast<uintptr_t>(c.get()));
      if (c->is_showing()) {
        // get_location_on_screen throws for a component that is not showing,
        // so only include bounds while it is (the showing flag above tells
        // the two "hidden" states apart).
        auto bounds = Rectangle { c->get_location_on_screen(), c->get_size() };
        key += '|';
        key += std::to_string(bounds.x);
        key += ',';
        key += std::to_string(bounds.y);
        key += ',';
        key += std::to_string(bounds.width);
        key += ',';
        key += std::to_string(bounds.height);
      } else {
        key += "|-1"; // paint() shows "bounds=(component no longer showing)"
      }
    } else {
      key = "-";
    }
    key += '@';
    key += std::to_string(this->info->pointer.x);
    key += ',';
    key += std::to_string(this->info->pointer.y);
    return key;
  }

  std::string last_key;

public:
  explicit HoverPanel(const std::shared_ptr<HoverInfo> &info) :
      info(info) {
    set_opaque(true);
    set_background_color(Color { 24, 26, 34 });
    set_foreground_color(Color { 200, 200, 205 });
    // The panel is painted once when the frame is shown; seed the key with
    // that first content so the first mouse move does not repaint it again.
    this->last_key = content_key();
  }

  // Repaints only when the displayed content actually changed. A mouse move
  // that stays inside the same cell, or over an already-hovered component,
  // would otherwise schedule a repaint of identical rows on every event.
  void update_if_changed() {
    auto key = content_key();
    if (key != this->last_key) {
      this->last_key = std::move(key);
      repaint();
    }
  }

  // Three lines of the active screen's cell metrics; a live backend switch
  // changes them with the cell height.
  void update_ui() override {
    Component::update_ui();
    set_preferred_size(Dimension { 0, 3 * screen.get_text_metrics()->get_line_height() });
  }

  void paint(Graphics &g) override {
    auto w = get_width();
    auto h = get_height();
    if (w <= 0 or h <= 0) {
      return;
    }

    auto metrics = screen.get_text_metrics();
    auto line = metrics->get_line_height();

    g.set_background_color(Color { 24, 26, 34 });
    g.fill_rect(0, 0, w, h);
    g.set_foreground_color(Color { 200, 200, 205 });

    auto y = 0;
    if (this->info->has_component and this->info->component) {
      auto c = this->info->component;
      auto const &component = *c;
      auto name = c->get_name();
      char id[32];
      std::snprintf(id, sizeof id, "%p", static_cast<const void *>(c.get()));

      g.draw_string("hover: " + std::to_string(typeid(component)) + "  name=\"" + (name.empty() ? "(unnamed)" : name) + "\"  id=" + id, 1, y);
      y += line;
      if (c->is_showing()) {
        // The popup menu can hide under a stationary pointer (picking an item
        // closes it without a MOUSE_EXITED), so the hovered component may be
        // gone by the time this panel repaints. get_location_on_screen throws
        // for a component that is not showing, so only ask for bounds while it
        // is; otherwise report that it is hidden instead of crashing.
        auto bounds = Rectangle { c->get_location_on_screen(), c->get_size() };
        g.draw_string("bounds=(x=" + std::to_string(bounds.x) + ", y=" + std::to_string(bounds.y) + ", w=" + std::to_string(bounds.width) + ", h=" + std::to_string(bounds.height) + ")", 1, y);
      } else {
        g.draw_string("bounds=(component no longer showing)", 1, y);
      }
      y += line;
    } else {
      g.draw_string("hover: (none)", 1, y);
      y += line;
    }
    g.draw_string("pointer=(x=" + std::to_string(this->info->pointer.x) + ", y=" + std::to_string(this->info->pointer.y) + ")", 1, y);
  }
};

// Screen listener that follows the synthesized mouse enter/exit events and
// the raw mouse movement/drag, keeping the hover panel current.
class HoverTracker: public EventListener<Event> {
  std::shared_ptr<HoverInfo> info;
  std::shared_ptr<HoverPanel> panel;

  // Updates the pointer position from a mouse event given in source-local
  // coordinates and shows the window itself when no interactive component is
  // underneath.
  void track(MouseEvent &m) {
    if (auto c = std::dynamic_pointer_cast<Component>(m.source)) {
      this->info->pointer = convert_point_to_screen(m.x, m.y, c);
      if (not this->info->has_component) {
        // The pointer is over a dead area of a window (background, chrome,
        // a paint-only panel): reflect the window so the panel still shows
        // something meaningful instead of a stale component.
        this->info->component = c;
        this->info->has_component = true;
      }
    } else {
      this->info->pointer = { m.x, m.y };
    }
  }

  // Drops a hovered component that is no longer on screen. The popup menu can
  // hide under a stationary pointer -- picking an item closes its window
  // without a MOUSE_EXITED ever being synthesized -- so the tracked component
  // would otherwise stay "hovered" while hidden, and the hover panel's next
  // repaint would call get_location_on_screen() on it and crash.
  void drop_if_stale() {
    if (this->info->component and not this->info->component->is_showing()) {
      this->info->component = nullptr;
      this->info->has_component = false;
    }
  }

public:
  HoverTracker(const std::shared_ptr<HoverInfo> &info, const std::shared_ptr<HoverPanel> &panel) :
      info(info), panel(panel) {
  }

  void event_dispatched(Event &e) override {
    drop_if_stale();
    if (e.id == MouseOverEvent::MOUSE_ENTERED) {
      if (auto c = std::dynamic_pointer_cast<Component>(e.source)) {
        this->info->component = c;
        this->info->has_component = true;
        auto &m = static_cast<MouseOverEvent &>(e);
        this->info->pointer = convert_point_to_screen(m.x, m.y, c);
      }
      this->panel->update_if_changed();
    } else if (e.id == MouseOverEvent::MOUSE_EXITED) {
      if (auto c = std::dynamic_pointer_cast<Component>(e.source); c == this->info->component) {
        this->info->component = nullptr;
        this->info->has_component = false;
      }
      auto &m = static_cast<MouseOverEvent &>(e);
      if (auto c = std::dynamic_pointer_cast<Component>(e.source)) {
        this->info->pointer = convert_point_to_screen(m.x, m.y, c);
      } else {
        this->info->pointer = { m.x, m.y };
      }
      this->panel->update_if_changed();
    } else if (e.id == MouseMoveEvent::MOUSE_MOVED or e.id == MouseDragEvent::MOUSE_DRAGGED) {
      track(static_cast<MouseEvent &>(e));
      this->panel->update_if_changed();
    }
  }
};

// The frame and its hover tracker, returned to main: set_type recreates the
// screen, so main re-registers the tracker on the new screen after a switch.
class MenuBarPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Menu bar";
  }

  std::vector<std::string> description() const override {
    return {
      "The menu bar itself: plain, check and radio items, separators and the",
      "Scheme/Indent submenus. Hovering a widget prints what the pointer sees.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto state = this->state;

    auto demo = make_component<Menu>("Demo");
    demo->set_mnemonic('D');
    add_item(demo, "New", 'N', KeyStroke { KeyEvent::VK_N, InputEvent::CTRL_DOWN }, [state] {
      advance_palette(state, "Demo: New");
    });
    add_item(demo, "Open", 'O', KeyStroke { KeyEvent::VK_O, InputEvent::CTRL_DOWN }, [state] {
      advance_palette(state, "Demo: Open");
    });
    add_item(demo, "Save", 'S', KeyStroke { KeyEvent::VK_S, InputEvent::CTRL_DOWN }, [state] {
      advance_palette(state, "Demo: Save");
    });
    demo->add_separator();
    add_check_item(demo, "Word Wrap", 'w', [state] {
      advance_palette(state, "Demo: Word Wrap");
    });
    add_check_item(demo, "Show Line Numbers", 'l', [state] {
      advance_palette(state, "Demo: Show Line Numbers");
    });
    demo->add_separator();

    auto scheme_menu = make_component<Menu>("Scheme");
    scheme_menu->set_mnemonic('c');
    state->scheme_group = std::make_shared<ButtonGroup>();
    auto classic = add_radio_item(scheme_menu, state->scheme_group, "Classic", 'C', [state] {
      advance_palette(state, "Demo: Scheme: Classic");
    });
    classic->set_selected(true);
    add_radio_item(scheme_menu, state->scheme_group, "Dark", 'D', [state] {
      advance_palette(state, "Demo: Scheme: Dark");
    });
    add_radio_item(scheme_menu, state->scheme_group, "System", 'S', [state] {
      advance_palette(state, "Demo: Scheme: System");
    });
    demo->add(scheme_menu);

    auto edit = make_component<Menu>("Edit");
    edit->set_mnemonic('E');
    add_item(edit, "Cut", 't', KeyStroke { KeyEvent::VK_X, InputEvent::CTRL_DOWN }, [state] {
      advance_palette(state, "Edit: Cut");
    });
    add_item(edit, "Copy", 'C', KeyStroke { KeyEvent::VK_INSERT, InputEvent::CTRL_DOWN }, [state] {
      advance_palette(state, "Edit: Copy", 2);
    });
    add_item(edit, "Paste", 'P', KeyStroke { KeyEvent::VK_V, InputEvent::CTRL_DOWN }, [state] {
      advance_palette(state, "Edit: Paste", 3);
    });
    edit->add_separator();
    add_item(edit, "Select All", 'A', KeyStroke { KeyEvent::VK_A, InputEvent::CTRL_DOWN }, [state] {
      advance_palette(state, "Edit: Select All");
    });
    add_item(edit, "Delete", 'D', std::nullopt, [state] {
      advance_palette(state, "Edit: Delete");
    });
    edit->add_separator();
    add_check_item(edit, "Case Sensitive", 's', [state] {
      advance_palette(state, "Edit: Case Sensitive");
    });
    edit->add_separator();

    auto indent_menu = make_component<Menu>("Indent");
    indent_menu->set_mnemonic('I');
    state->indent_group = std::make_shared<ButtonGroup>();
    add_radio_item(indent_menu, state->indent_group, "None", 'N', [state] {
      advance_palette(state, "Edit: Indent: None");
    });
    add_radio_item(indent_menu, state->indent_group, "Tabs", 'T', [state] {
      advance_palette(state, "Edit: Indent: Tabs");
    });
    auto spaces = add_radio_item(indent_menu, state->indent_group, "Spaces", 'S', [state] {
      advance_palette(state, "Edit: Indent: Spaces");
    });
    spaces->set_selected(true);
    edit->add(indent_menu);

    return { demo, edit };
  }

  void activate() override {
    if (not this->state) {
      return;
    }
    screen.add_listener(EventType::MOUSE_MOVE | EventType::MOUSE_DRAG | EventType::MOUSE_OVER, this->state->hover_tracker);
  }

  void deactivate() override {
    if (not this->state) {
      return;
    }
    screen.remove_listener(this->state->hover_tracker);
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->state = std::make_shared<DemoState>();
    auto cell = screen.get_text_metrics()->get_line_height();

    auto content = make_component<Panel>();
    this->state->content = content;
    content->set_name("content");
    add(content, BorderLayout::CENTER);
    set_border(std::make_shared<EmptyBorder>(2 * cell, 2 * cell, 2 * cell, 2 * cell));
    apply_palette(this->state);

    auto hover_info = std::make_shared<HoverInfo>();
    auto hover_panel = make_component<HoverPanel>(hover_info);
    add(hover_panel, BorderLayout::SOUTH);
    hover_panel->set_name("hover panel");
    this->state->hover_tracker = std::make_shared<HoverTracker>(hover_info, hover_panel);
    apply_metric_sizes();
  }

  void apply_backend() override {
    apply_metric_sizes();
    if (this->state and this->state->content) {
      apply_palette(this->state);
    }
  }

private:
  void apply_metric_sizes() {
    auto cell = screen.get_text_metrics()->get_line_height();
    set_border(std::make_shared<EmptyBorder>(2 * cell, 2 * cell, 2 * cell, 2 * cell));
  }

  std::shared_ptr<DemoState> state;
};

}

std::shared_ptr<DemoPage> make_menu_bar_page() {
  return make_component<MenuBarPage>();
}

}
