#pragma once

#include <tui++/RootPane.h>
#include <tui++/Shadow.h>
#include <tui++/Timer.h>
#include <tui++/WindowMouseEventDispatcher.h>
#include <tui++/KeyboardFocusManager.h>

#include <tui++/event/WindowEvent.h>

#include <chrono>
#include <optional>
#include <string_view>

namespace tui {

enum class WindowType {
  NORMAL,
  POPUP,
  UTILITY
};

class Screen;
class KeyboardFocusManager;

class Window: public ComponentExtension<Component, WindowEvent>, public RootPaneContainer {
  using base = Component;

  std::shared_ptr<Window> owner;
  const WindowType type;

  std::vector<std::weak_ptr<Window>> owned_windows;
  std::shared_ptr<WindowMouseEventDispatcher> mouse_event_dispatcher;

  Property<std::string> title { this, "Title" };
  Property<bool> focusable_window_state { this, "FocusableWindowState", true };
  Property<bool> always_on_top { this, "AlwaysOnTop", false };

  // Whether the pointer sees through the window: a transparent window paints
  // and stacks like any other, but Screen::get_window_at skips it, so input
  // reaches the window beneath. A tooltip uses this to stay out of the way of
  // the click that dismisses it.
  Property<bool> mouse_transparent { this, "MouseTransparent", false };

  // What the window chrome lets a pointer do (see RootPaneUI). A popup has no
  // decoration and ignores all of them; a Frame and a Dialog default to all of
  // them. Maximizing is a property of its own, the way Swing's JInternalFrame
  // keeps maximizable apart from resizable: a fixed-size window may still be
  // maximized, and a resizable one may refuse to.
  Property<bool> resizable { this, "Resizable", true };
  Property<bool> maximizable { this, "Maximizable", true };
  Property<bool> movable { this, "Movable", true };
  Property<bool> closable { this, "Closable", true };
  // Whether the bottom-right grow grip is painted; the window's borders and
  // corners still resize. A theme can hide the grip with an empty glyph too.
  Property<bool> grip { this, "Grip", true };

  // The bounds to return to when a maximized window is restored. Only
  // set_maximized writes it: a program that resizes a maximized window keeps
  // the saved bounds, and the next restore returns to them.
  std::optional<Rectangle> restore_bounds;
  bool maximized = false;

  // The window's drop shadow, installed from the theme by its kind (see
  // get_shadow_key) and overridable per window (set_shadow).
  Property<std::optional<Shadow>> shadow { this, "Shadow" };

  // The attention flash: `flash_on` is the lit phase RootPaneUI::paint_flash
  // tints the window with, and `flash_ticks` counts the phases left to toggle.
  // The defaults fall back to the theme's Window.Flash* keys, which a scoped
  // block (Dialog { ... }) can override per window kind.
  constexpr static int FLASH_PERIOD = 100;
  constexpr static int FLASH_PULSES = 2;
  bool flash_on = false;
  int flash_ticks = 0;
  Timer flash_timer { std::chrono::milliseconds { FLASH_PERIOD }, [this] {
                       flash_tick();
                     } };

  std::weak_ptr<Component> temporary_lost_component;

  struct {
    unsigned in_show :1 = false;
    unsigned before_first_show :1 = true;
    unsigned opened :1 = false;
  };

protected:
  std::shared_ptr<RootPane> root_pane;

  // What close() does once no listener vetoed it. A window hides itself; a
  // dialog records its cancel-like standard button first.
  virtual void do_default_close();

protected:
  Window(WindowType type = WindowType::NORMAL) :
      type(type) {
  }

  Window(const std::shared_ptr<Window> &owner, WindowType type = WindowType::NORMAL) :
      owner(owner), type(type) {
  }

  virtual ~Window() {
    if (this->owner) {
      // Drop this window's weak entry in the owner's list. shared_from_this()
      // is unusable here: when the last reference is being released the weak
      // handle has already expired (and the entry expires on its own anyway).
      with_tree_locked([this] {
        std::erase_if(this->owner->owned_windows, [this](auto const &candidate) {
          return candidate.expired() or candidate.lock().get() == this;
        });
      });
    }
  }

  virtual void init() override;
  // Re-reads the theme's shadow on a theme change; a program's set_shadow
  // keeps the shadow it chose.
  virtual void update_ui() override;
  virtual std::shared_ptr<RootPane> create_root_pane() const;

  friend class Screen;

protected:
  void add_impl(const std::shared_ptr<Component> &c, const Constraints &constraints, int z_order) noexcept (false) override;
  void add_notify() override;

  void paint_children(Graphics &g) override;

  void show() override;
  void hide() override;

  // The window's own part of a hide -- its visible state, its events and its
  // listeners -- without touching the screen's window list. Window::hide runs
  // it once the screen has dropped the window; Screen::hide_window runs it
  // for every window it takes off the list, because a hidden window takes the
  // popups stacked above it with it and each of them has to come down the
  // same way (see Screen::hide_window).
  void hide_impl();

  void dispatch_event_to_self(Event &e) {
    base::dispatch_event(e);
  }

  // The theme key of the shadow a window of this kind casts. A popup window's
  // key is chosen by whatever opened it (see Popup), so a combo box dropdown
  // and a menu popup can shade differently; a frame fills the screen and
  // defines no shadow of its own.
  virtual std::string_view get_shadow_key() const {
    return "Window.Shadow";
  }

  // Shades the window's shadow into the graphics before the window's content
  // is painted over its middle (see Screen::paint). The graphics is the
  // screen's own, in screen coordinates and untranslated, so the shadow lands
  // where the window is -- not where the window's own paint context sits.
  void paint_shadow(Graphics &g);

public:
  const std::string& get_title() const {
    return this->title;
  }

  void set_title(const std::string &title) {
    if (this->title == title) {
      return;
    }
    this->title = title;
    // The title is part of the window chrome, painted by the root pane's
    // delegate; the window has no repaint of its own to request.
    this->chrome_changed();
  }

  // Whether the user may resize the window by dragging its border or
  // corners; the grow grip is a separate flag. A window without a decoration
  // ignores it.
  bool is_resizable() const {
    return this->resizable;
  }
  void set_resizable(bool value);

  bool is_maximizable() const {
    return this->maximizable;
  }
  void set_maximizable(bool value);

  bool is_movable() const {
    return this->movable;
  }
  void set_movable(bool value);

  bool is_closable() const {
    return this->closable;
  }
  void set_closable(bool value);

  bool is_grip() const {
    return this->grip;
  }
  void set_grip(bool value);

  // Whether the window fills the screen because the user (or the program)
  // maximized it. The flag is changed by set_maximized alone; a program that
  // resizes a maximized window keeps it set until the window is restored.
  bool is_maximized() const {
    return this->maximized;
  }

  // Maximizes the window to the screen, saving its bounds; false restores the
  // saved bounds (clamped to the current screen). Maximizing is offered only to
  // a maximizable window; restoring always works, even after the program turned
  // maximizing off. WINDOW_STATE_CHANGED is fired after the bounds moved.
  void set_maximized(bool value);

  // Takes the window down through its close path: the window's WINDOW_CLOSING
  // listeners run first and one may consume the event to veto the close; then
  // do_default_close runs (a window hides itself, a dialog records its
  // cancel-like standard button) and WINDOW_CLOSED is fired. A window that does
  // not allow closing ignores the call.
  void close();

  // Flashes the window to draw attention to it: while it pulses the window
  // tints towards "Window.FlashColor" by "Window.FlashOpacity" and returns to
  // its normal face. "Window.FlashPeriod" (milliseconds per phase) and
  // "Window.FlashPulses" shape the timing; a Dialog block can override them
  // for dialogs. A press on a window a modal dialog blocks flashes that
  // dialog. A hidden window ignores it.
  void flash();

  // True while the flash is in its lit phase.
  bool is_flashing() const {
    return this->flash_on;
  }

  // Moves and resizes the window, damaging the area it left and the area it
  // took (a window has no parent that would repaint it, so Component::set_bounds
  // alone would leave the old cells on screen).
  virtual void set_bounds(int x, int y, int width, int height) override;

  // Brings the window to the front of the screen's stack; the window must be
  // showing.
  void to_front();

  // "tui::Frame(My App)": windows identify themselves by their title
  // (an explicit name still wins).
  std::string to_string() const override;

  virtual void remove(const std::shared_ptr<Component> &c) override;
  virtual void set_layout(const std::shared_ptr<Layout> &layout) override;
  virtual void dispatch_event(Event &e) override;

  // The shadow this window casts, if any: the theme's shadow of its kind,
  // unless the application set one, and nothing at all while the global
  // shadow switch is off (see Shadow::set_enabled).
  std::optional<Shadow> get_shadow() const;

  void set_shadow(std::optional<Shadow> const &shadow);

  virtual bool is_opaque() const override;

  virtual bool is_displayable() const override {
    return true;
  }

  virtual void paint(Graphics &g) override {
    validate();
    base::paint(g);
  }

  bool is_focus_cycle_root() const override {
    return true;
  }

  WindowType get_type() const {
    return this->type;
  }

  // Whether this window blocks the input of `window` while it is showing:
  // false for every window kind but a modal dialog (see Dialog::blocks).
  virtual bool blocks(const std::shared_ptr<Window> &window) const {
    return false;
  }

  // The showing modal window that holds this window's input right now, or null.
  std::shared_ptr<Window> get_modal_blocker() const;

  // Whether some modal window of the screen blocks this window: its mouse and
  // key events are dropped and it cannot take the focus until the modal window
  // is dismissed.
  bool is_modal_blocked() const {
    return get_modal_blocker() != nullptr;
  }

  std::shared_ptr<Window> get_owner() const {
    return this->owner;
  }

  bool is_focused() const {
    return KeyboardFocusManager::single->get_focused_window().get() == this;
  }

  // Whether the terminal window holds the OS focus. A text view hides its
  // caret while it is false; the DECSET 1004 reports update it (see
  // Screen::is_terminal_focused).
  bool is_terminal_focused() const;

  std::shared_ptr<Component> get_focus_owner() const;

  std::shared_ptr<Component> get_most_recent_focus_owner() const;

  bool is_focusable_window() const;

  bool get_focusable_window_state() const {
    return this->focusable_window_state;
  }
  void set_focusable_window_state(bool state);

  void set_always_on_top(bool value);
  bool is_always_on_top() const {
    return this->always_on_top;
  }

  void set_mouse_transparent(bool value);
  bool is_mouse_transparent() const {
    return this->mouse_transparent;
  }

  std::shared_ptr<RootPane> get_root_pane() const override final;
  std::shared_ptr<Component> get_content_pane() const override final;
  void set_content_pane(const std::shared_ptr<Component> &content_pane) override final;
  std::shared_ptr<LayeredPane> get_layered_pane() const override final;
  void set_layered_pane(const std::shared_ptr<LayeredPane> &layered_pane) override final;
  std::shared_ptr<Component> get_glass_pane() const override final;
  void set_glass_pane(const std::shared_ptr<Component> &glass_pane) override final;

  void set_root_pane(const std::shared_ptr<RootPane> &root_pane);

  void pack();

private:
  // The chrome (title, controls, grip) reads the window's state, so a change to
  // one of the flags repaints the root pane's chrome.
  void chrome_changed();

  void flash_tick();
  void stop_flash();

  std::shared_ptr<Component> get_temporary_lost_component() const {
    return this->temporary_lost_component.lock();
  }

  std::shared_ptr<Component> set_temporary_lost_component(const std::shared_ptr<Component> &component) {
    auto prev = get_temporary_lost_component();
    // Check that "component" is an acceptable focus owner and don't store it otherwise
    // - or later we will have problems with opposite while handling  WINDOW_GAINED_FOCUS
    if (not component or component->can_be_focus_owner()) {
      this->temporary_lost_component = component;
    } else {
      this->temporary_lost_component.reset();
    }
    return prev;
  }

  // The screen rectangle the window's shadow covers (empty when it casts
  // none).
  Rectangle get_shadow_area() const;

  void enable_events_for_dispatching(EventTypeMask event_mask) {
    if (this->mouse_event_dispatcher) {
      // The dispatcher tracks the pointer to synthesize MOUSE_ENTERED /
      // MOUSE_EXITED events for the components that listen for them. No
      // component enables plain MOUSE_MOVED, so without this the over events
      // would never fire and hover (rollover) would be dead.
      if (event_mask & EventType::MOUSE_OVER) {
        event_mask |= EventType::MOUSE_MOVE;
      }
      this->mouse_event_dispatcher->enable_events(event_mask);
    }
  }

  void add_owned_window(const std::shared_ptr<Window> &w);
  void remove_owned_window(const std::shared_ptr<Window> &w);

  friend class Component;
  friend class KeyboardFocusManager;
  friend class WindowMouseEventDispatcher;
};

constexpr WindowEvent::WindowEvent(const std::shared_ptr<Window> &source_window, Type type, const std::shared_ptr<Window> &opposite_window) :
    Event(source_window, type), opposite_window(opposite_window) {
}

constexpr WindowEvent::WindowEvent(const std::shared_ptr<Window> &source, Type type) :
    WindowEvent(source, type, nullptr) {
}

constexpr std::shared_ptr<Window> WindowEvent::get_window() const {
  return std::dynamic_pointer_cast<Window>(this->source);
}

}
