#pragma once

#include <algorithm>
#include <mutex>
#include <memory>
#include <vector>
#include <concepts>
#include <unordered_set>
#include <unordered_map>

#include <tui++/Point.h>
#include <tui++/ImageScale.h>
#include <tui++/Color.h>
#include <tui++/Border.h>
#include <tui++/Cursor.h>
#include <tui++/Insets.h>
#include <tui++/Layout.h>
#include <tui++/Object.h>
#include <tui++/Dimension.h>
#include <tui++/Rectangle.h>
#include <tui++/Constraints.h>
#include <tui++/ComponentOrientation.h>
#include <tui++/FocusTraversalKeys.h>

#include <tui++/util/type_traits.h>

#include <tui++/event/EventSource.h>

#include <tui++/lookandfeel/ComponentUI.h>

namespace tui {
namespace laf {
class LookAndFeel;
}

class Window;
class Graphics;
class Component;
class PopupMenu;
class EventQueue;
class KeyboardManager;
class Image;
class Action;
class ActionMap;
class InputMap;
class ComponentInputMap;
class FocusTraversalPolicy;
class KeyStroke;
class KeyboardFocusManager;

template<typename T>
constexpr bool is_component_v = std::is_base_of_v<Component, T>;

class Component: public Object, public std::enable_shared_from_this<Component>, public EventSource<ComponentEvent, ContainerEvent, FocusEvent, HierarchyEvent, HierarchyBoundsEvent, KeyEvent, PasteEvent, TerminalFocusEvent,
    MousePressEvent, MouseClickEvent, MouseMoveEvent, MouseOverEvent, MouseWheelEvent> {
  using base = EventSource<ComponentEvent, ContainerEvent, FocusEvent, HierarchyEvent, HierarchyBoundsEvent, KeyEvent, PasteEvent, TerminalFocusEvent, MousePressEvent, MouseClickEvent, MouseMoveEvent, MouseOverEvent, MouseWheelEvent>;

protected:
  static std::recursive_mutex tree_mutex;

  EventTypeMask event_mask = KEY_EVENT_MASK;

  std::string name;

  // Monotonic per-instance number assigned at construction; disambiguates
  // components that have no name in to_string().
  const unsigned log_id;

  std::shared_ptr<Border> border;

  std::vector<std::shared_ptr<Component>> components;
  std::weak_ptr<Component> parent;
  std::weak_ptr<Window> mouse_capture_window;

  std::shared_ptr<Layout> layout;

  /**
   * The component inside this Component that currently has the input focus (or, if the input focus is
   * currently outside this Component, the component to which focus will return if and when this Component regains focus).
   */
  mutable std::weak_ptr<Component> focus_component;

  Point location { };
  Dimension size { };

  // Set while a host paints this component outside the window tree (see
  // set_display_origin).
  std::optional<Point> display_origin;

  Property<float> alignment_x { this, "AlignmentX", CENTER_ALIGNMENT };
  Property<float> alignment_y { this, "AlignmentY", CENTER_ALIGNMENT };

  Property<ComponentOrientation> orientation { this, "ComponentOrientation", ComponentOrientation::UNKNOWN };

  // The explicitly requested sizes; when set they win over every computed
  // size. The layout-computed sizes are cached in preferred_cache,
  // minimum_cache and maximum_cache instead (see get_preferred_size,
  // get_minimum_size and get_maximum_size).
  mutable Property<std::optional<Dimension>> minimum_size { this, "MinimumSize" };
  mutable Property<std::optional<Dimension>> maximum_size { this, "MaximumSize" };
  mutable Property<std::optional<Dimension>> preferred_size { this, "PreferredSize" };

  // The layout-computed sizes (a leaf's minimum is its own size); invalidate()
  // drops them, so a layout or backend change (a child resized, hidden, given
  // new text, a switched screen's metrics) is picked up by the next query.
  mutable std::optional<Dimension> preferred_cache;
  mutable std::optional<Dimension> minimum_cache;
  mutable std::optional<Dimension> maximum_cache;

  struct {
    unsigned is_valid :1;
    unsigned is_focus_traversable_overridden :1;
    unsigned was_focus_owner :1;
    unsigned inherits_popup_menu :1;
    unsigned is_repainting :1;
  } flags { };

  Property<bool> enabled { this, "Enabled", true };
  Property<bool> visible { this, "Visible", true };
  Property<bool> focusable { this, "Focusable", true };
  Property<std::optional<Cursor>> cursor { this, "Cursor" };
  Property<std::optional<Color>> background_color { this, "BackgroundColor" };
  Property<std::optional<Color>> foreground_color { this, "ForegroundColor" };
  Property<std::shared_ptr<Image const>> background_image { this, "BackgroundImage" };
  Property<ImageScale> background_image_scale { this, "BackgroundImageScale", ImageScale::FILL };

  mutable std::shared_ptr<InputMap> focus_input_map;
  mutable std::shared_ptr<InputMap> ancestor_input_map;
  mutable std::shared_ptr<ComponentInputMap> window_input_map;
  mutable std::shared_ptr<ActionMap> action_map;

  Property<std::shared_ptr<FocusTraversalPolicy>> focus_traversal_policy { this, "FocusTraversalPolicy" };
  bool focus_traversal_policy_provider = false;

  /**
   * Indicates whether this Component is the root of a focus traversal cycle. Once focus enters a traversal cycle, typically it cannot
   * leave it via focus traversal unless one of the up- or down-cycle keys is pressed. Normal traversal is limited to this Container, and
   * all of this Container's descendants that are not descendants of inferior focus cycle roots.
   */
  Property<bool> focus_cycle_root { this, "FocusCycleRoot", false };
  Property<bool> opaque { this, "Opaque" };

  // How strongly this component and its subtree show over what is beneath:
  // 0 leaves the backdrop, 1 paints normally, values between composite the
  // subtree as one group (see Graphics::push_opacity).
  double opacity = 1.0;

  // The theme's "<Prefix>.CornerRadius": a positive value rounds the
  // component's background fill with the backend's corner radius (half the
  // font size on the pixel screen), 0 keeps square corners.
  Property<int> corner_radius { this, "CornerRadius" };

  // Focus traversal keys (Tab/Shift+Tab) are enabled on every component by
  // default; components that use the keys for themselves -- the text area
  // inserts a tab character -- switch them off.
  Property<bool> focus_traversal_keys_enabled { this, "FocusTraversalKeysEnabled", true };
  std::vector<std::shared_ptr<const std::unordered_set<KeyStroke>>> focus_traversal_keys;

  /**
   * Indicates whether valid containers should also traverse their
   * children and call the validate_tree() method on them.
   */
  static bool descend_unconditionally_when_validating;

  std::unordered_map<std::string_view, PropertyValue> client_properties;

  Property<std::shared_ptr<PopupMenu>> component_popup_menu { this, "ComponentPopupMenu" };
  Property<std::string> tool_tip_text { this, "ToolTipText" };

  Property<std::shared_ptr<laf::ComponentUI>> ui { this, "UI" };

  Component *painting_child = nullptr;

public:
  constexpr static float TOP_ALIGNMENT = 0;
  constexpr static float BOTTOM_ALIGNMENT = 1.0;
  constexpr static float CENTER_ALIGNMENT = 0.5;
  constexpr static float LEFT_ALIGNMENT = 0;
  constexpr static float RIGHT_ALIGNMENT = 1.0;

  enum InputCondition {
    // Command should be invoked when the component has the focus.
    WHEN_FOCUSED = 0,
    // Command should be invoked when the receiving component is an ancestor of the focused component or is itself the focused component.
    WHEN_ANCESTOR_OF_FOCUSED_COMPONENT = 1,
    // Command should be invoked when the receiving component is in the window that has the focus or is itself the focused component.
    WHEN_IN_FOCUSED_WINDOW = 2
  };

  enum ObscuredState {
    NOT_OBSCURED,
    PARTIALLY_OBSCURED,
    COMPLETELY_OBSCURED
  };

private:
  static unsigned next_log_id();

  void repaint_parent_if_needed(int old_x, int old_y, int old_width, int old_height) {
    if (auto parent = this->parent.lock(); parent and is_showing()) {
      // Have the parent redraw the area this component occupied.
      parent->repaint(old_x, old_y, old_width, old_height);
      // Have the parent redraw the area this component *now* occupies.
      repaint();
    }
  }

  // repaint() bubbles up the component tree; `source` is the component whose
  // repaint() started the request, carried all the way to the top-level
  // window so the screen can log what is being repainted.
  void repaint_from(int x, int y, int width, int height, std::shared_ptr<Component> const &source);

  /**
   * Invalidates the component unless it is already invalid.
   */
  void invalidate_if_valid() {
    if (is_valid()) {
      invalidate();
    }
  }

  void validate_tree() {
    if (not this->flags.is_valid or descend_unconditionally_when_validating) {
      do_layout();
      // The component's own layout is current from here on. Marking it valid
      // before the children run lets a child that resizes the content -- and
      // revalidates the layout above it during its own validation -- leave
      // this component invalid, so the scheduled validation pass runs. Setting
      // the flag after the loop would swallow that request and leave the
      // container laid out against a content size the child only reported
      // afterwards.
      this->flags.is_valid = true;
      for (auto &&c : this->components) {
        if (not c->is_valid() or descend_unconditionally_when_validating) {
          if (not is_window(c)) {
            c->validate_tree();
          } else {
            c->validate();
          }
        }
      }
    }
  }

  void validate_unconditionally() {
    descend_unconditionally_when_validating = true;
    validate();
    descend_unconditionally_when_validating = false;
  }

  std::shared_ptr<ActionMap> get_action_map(bool create) const;
  std::shared_ptr<InputMap> get_input_map(InputCondition condition, bool create) const;

  std::shared_ptr<Component> find_traversal_root() const;

  bool is_request_focus_accepted(bool temporary, bool focused_window_change_allowed, FocusEvent::Cause cause);

  bool is_parent_of(std::shared_ptr<Component> component) const;
  void clear_current_focus_cycle_root_on_hide();
  void clear_most_recent_focus_owner_on_hide();

  // The delegate swap behind update_ui(): a look-and-feel change or a live
  // switch reinstalls through update_ui, not by replacing a delegate directly.
  void set_ui(std::shared_ptr<laf::ComponentUI> const &ui);

  ObscuredState get_obscured_state(int component_index, Rectangle const &bounds) const;

  void paint_immediately_impl(Rectangle const &bounds) const;

  void register_with_keyboard_manager(KeyStroke const &key_stroke) const;
  void unregister_with_keyboard_manager(KeyStroke const &key_stroke) const;

protected:
  Component() :
      log_id(next_log_id()) {
  }

  virtual void init();

  // "tui::MenuItem(Save)": `label` wrapped with this component's dynamic
  // type name. Shared by to_string() and its overrides so every component
  // prints in the same shape.
  std::string describe(std::string const &label) const;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

protected:
  static bool is_window(const std::shared_ptr<const Component> &component);

  constexpr static auto npos = std::numeric_limits<size_t>::max();

  size_t get_component_index(const Component *component) const {
    for (auto index = 0U; index != this->components.size(); ++index) {
      if (this->components[index].get() == component) {
        return index;
      }
    }
    return npos;
  }

  void enable_events(EventTypeMask event_mask);
  void disable_events(EventTypeMask event_mask);

  virtual void event_listener_mask_updated(const EventTypeMask &removed, const EventTypeMask &added) override;

  virtual void show();
  virtual void hide();

  void assert_adding_none_window(const std::shared_ptr<const Component> &c) noexcept (false);
  void assert_adding_none_cyclic(const std::shared_ptr<const Component> &c) noexcept (false);

  virtual void add_impl(const std::shared_ptr<Component> &c, const Constraints &constraints, int z_order) noexcept (false);

  virtual void add_notify();
  virtual void remove_notify();

  void add_delicately(const std::shared_ptr<Component> &c, const std::shared_ptr<Component> &parent, int z_order);
  bool remove_delicately(const std::shared_ptr<Component> &c, const std::shared_ptr<Component> &new_parent, int new_z_order);

  /**
   * Set the parent container of this component. This is intended to be called by Container objects only. Note that we use a WeakReference
   * so that the parent can be garbage- collected when there are no more strong references to it.
   */
  void set_parent(const std::shared_ptr<Component> &component) {
    this->parent = component;

    if (component) {
      // If this component's colors have not been set yet, inherit the parent's colors.
//    if (not get_foreground()) {
//      set_foreground(component->get_foreground());
//    }
//
//    if (not get_background()) {
//      set_background(component->get_background());
//    }
    }
  }

  bool is_recursively_visible() const {
    if (this->visible) {
      if (auto parent = get_parent()) {
        return parent->is_recursively_visible();
      }
      return true;
    }
    return false;
  }

  /**
   * Lays out this container's components through its layout. Most programs
   * should not call this directly; they invoke validate() instead.
   */
  virtual void do_layout() {
    if (this->layout) {
      auto self = shared_from_this();
      this->layout->layout(self);
      // A caching layout (BoxLayout, OverlayLayout) measured the children's
      // requirements before placing them, and a leaf's minimum is its current
      // size: drop the cache so a later size query reads the bounds just
      // assigned, not the ones the children had when the layout started.
      this->layout->invalidate_layout(self);
    }
  }

  virtual void paint_component(Graphics &g);
  virtual void paint_border(Graphics &g);
  virtual void paint_children(Graphics &g);

  /**
   * Set this container's current keyboard focus. Called by the requestFocus() method of the contained component.
   */
  void set_focus(std::shared_ptr<Component> focus) {
    this->focus_component = focus;
    if (auto parent = get_parent()) {
      parent->set_focus(shared_from_this());
    }
  }

  virtual void process_event(FocusEvent &e) override {
    base::process_event(e);
  }

  virtual void process_event(MousePressEvent &e) override {
    base::process_event(e);
  }

  virtual void process_event(KeyEvent &e) override {
    base::process_event(e);
    if (not e.consumed and e.id != KeyEvent::KEY_RELEASED) {
      e.consumed = process_key_bindings(e);
    }
  }

  virtual bool process_key_bindings(KeyEvent &e);

  virtual bool process_key_binding(const KeyStroke &ks, KeyEvent &e, InputCondition condition);

  static bool process_key_bindings_for_all_components(KeyEvent &e, std::shared_ptr<Component> container);
  static bool notify_action(const std::shared_ptr<Action> &action, const KeyStroke &ks, KeyEvent &e, const std::shared_ptr<Component> &sender);

  std::shared_ptr<Component> get_traversal_root() const {
    if (is_focus_cycle_root()) {
      return find_traversal_root();
    }

    return get_focus_cycle_root_ancestor();
  }

  std::shared_ptr<Component> get_next_focus_candidate() const;

  bool transfer_focus(bool clear_on_failure);
  bool transfer_focus_backward(bool clear_on_failure);

  bool request_focus(bool temporary, bool focused_window_change_allowed, FocusEvent::Cause cause);

  bool request_focus(bool temporary, FocusEvent::Cause cause) {
    return request_focus(temporary, true, cause);
  }

  bool dispatch_mouse_wheel_to_ancestor(MouseWheelEvent &e);

  void create_hierarchy_events(HierarchyEvent::Type type, const std::shared_ptr<Component> &changed, const std::shared_ptr<Component> &changed_parent);
  void create_hierarchy_bounds_events(HierarchyBoundsEvent::Type type, const std::shared_ptr<Component> &changed, const std::shared_ptr<Component> &changed_parent);
  void create_child_hierarchy_events(HierarchyEvent::Type type);
  void create_child_hierarchy_bounds_events(HierarchyBoundsEvent::Type type);

  struct MouseHit {
    std::shared_ptr<Component> target;
    int depth = 0;    // levels below the component the search started at
    bool center = false; // the target contains the reported cell's centre
    int overlap = 0;  // pixels the target shares with the reported cell
  };

  virtual MouseHit find_mouse_event_target(Rectangle const &cell) const;

  bool can_be_focus_owner_recursively();
  bool can_contain_focus_owner(const std::shared_ptr<Component> &candidate);

  virtual std::shared_ptr<laf::ComponentUI> create_ui() {
    return {};
  }

  virtual bool always_on_top() const {
    return false;
  }

  void register_with_keyboard_manager(bool only_if_new);

  // Drops every stroke this component had registered with the
  // KeyboardManager (it is leaving the displayable tree).
  void unregister_with_keyboard_manager();

  friend class Window;
  friend class KeyboardManager;
  friend class KeyboardFocusManager;
  friend class laf::LookAndFeel;

public:
  virtual ~Component();

  std::string get_name() const {
    return this->name;
  }

  void set_name(std::string const &name) {
    this->name = name;
  }

  // Identification of this component, e.g. "tui::MenuBar(menu bar)" or
  // "tui::Panel(id=3)" (the per-instance id when no name is set).
  // Subclasses override it to identify themselves by their own content -- a
  // menu item's text, a window's title -- for better readability.
  virtual std::string to_string() const;

  // The installed look-and-feel delegate, untyped; a widget's own get_ui()
  // narrows it to its delegate class.
  std::shared_ptr<laf::ComponentUI> get_component_ui() const {
    return this->ui.value();
  }

  void add(const std::shared_ptr<Component> &component) noexcept (false) {
    add(component, { }, -1);
  }

  void add(const std::shared_ptr<Component> &component, int index) noexcept (false) {
    add(component, { }, index);
  }

  void add(const std::shared_ptr<Component> &component, const Constraints &constraints) noexcept (false) {
    add(component, constraints, -1);
  }

  void add(const std::shared_ptr<Component> &component, const Constraints &constraints, int index) noexcept (false) {
    add_impl(component, constraints, index);
  }

  /**
   * Removes the specified component from this container.
   */
  virtual void remove(const std::shared_ptr<Component> &c);
  virtual void remove(size_t index);

  virtual void dispatch_event(Event &e);

  template<typename T, typename ... Args>
  void dispatch_event(Args &&... args) {
    auto e = make_event<T>(shared_from_this(), std::forward<Args>(args)...);
    dispatch_event(e);
  }

  bool contains(int x, int y) const {
    return this->ui ? this->ui->contains(shared_from_this(), x, y) : (x >= 0 and x < get_width() and y >= 0 and y < get_height());
  }

  bool contains(const Point &p) const {
    return contains(p.x, p.y);
  }

  std::shared_ptr<Border> get_border() const {
    return this->border;
  }

  void set_border(std::shared_ptr<Border> const &border) {
    this->border = border;
  }

  ComponentOrientation get_component_orientation() const {
    return this->orientation;
  }

  std::vector<std::shared_ptr<Component>> const& get_components() const {
    return this->components;
  }

  std::shared_ptr<Component> get_component_at(int x, int y) const {
    for (auto &&c : this->components) {
      auto cx = c->get_x();
      auto cy = c->get_y();

      if (c->contains(x - cx, y - cy)) {
        return c;
      }
    }
    return {};
  }

  std::shared_ptr<Component> get_component_at(const Point &p) const {
    return get_component_at(p.x, p.y);
  }

  // The deepest component that accepts mouse events and overlaps `cell`, the
  // region the terminal reported the pointer in. The terminal identifies a
  // whole cell, not a pixel, so a widget whose box straddles two cells must
  // stay clickable from either: a container that merely contains the cell
  // centre loses to a deeper widget the pointer is visually on. Between
  // widgets at the same depth the one containing the centre wins (the click
  // could be anywhere in the cell), and the larger overlap breaks the last
  // tie. A host that forwards events to a detached component uses this too.
  std::shared_ptr<Component> get_mouse_event_target(Rectangle const &cell) const;

  size_t get_component_count() const {
    return this->components.size();
  }

  const std::shared_ptr<Component>& get_component(size_t index) const {
    return this->components[index];
  }

  size_t get_component_index(const std::shared_ptr<const Component> &component) const {
    return get_component_index(component.get());
  }

  int get_component_z_order(const std::shared_ptr<const Component> &c) const;
  void set_component_z_order(const std::shared_ptr<Component> &c, int new_z_order);

  /**
   * Return a reference to the (non-container) component inside this Container that has the keyboard input focus (or would have it, if the
   * focus was inside this container). If no component inside the container has the focus, choose the first FocusTraversable component.
   *
   * @return the Component in this container that would have the focus; never nullptr.
   */
  std::shared_ptr<Component> get_focus_component() const {
    if (not this->focus_component.lock() and has_children()) {
      for (auto &&c : this->components) {
        if (c->is_focusable()) {
          this->focus_component = c;
          break;
        }
      }
    }

    if (auto c = this->focus_component.lock()) {
      if (c->has_children()) {
        if (auto focus_component = c->get_focus_component()) {
          return focus_component;
        }
      }
    }
    return this->focus_component.lock();
  }

  Insets get_insets() const {
    if (this->border) {
      return this->border->get_border_insets(*this);
    } else {
      return {};
    }
  }

  int get_corner_radius() const {
    return this->corner_radius;
  }

  std::shared_ptr<Component> get_parent() const {
    return this->parent.lock();
  }

  template<typename T, std::enable_if_t<std::derived_from<T, Component>, bool> = true>
  std::shared_ptr<T> get_parent() const {
    for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
      if (auto candidate = std::dynamic_pointer_cast<T>(parent)) {
        return candidate;
      }
    }
    return {};
  }

  int get_x() const {
    return this->location.x;
  }

  int get_y() const {
    return this->location.y;
  }

  int get_height() const {
    return this->size.height;
  }

  int get_width() const {
    return this->size.width;
  }

  const Point& get_location() const {
    return this->location;
  }

  Point get_location_on_screen() const;

  // A host may paint the component outside the window tree (the theme
  // editor's preview samples do): `origin` is the screen point of the
  // component's top-left corner. While set, the component counts as showing
  // there, so hover, repaints and the popups it opens anchor to the painted
  // sample; null restores the window tree's answer.
  void set_display_origin(std::optional<Point> const &origin) {
    this->display_origin = origin;
  }

  std::optional<Point> const &get_display_origin() const {
    return this->display_origin;
  }

  const Dimension& get_size() const {
    return this->size;
  }

  Rectangle get_bounds() const {
    return {this->location, this->size};
  }

  Dimension get_preferred_size() const;
  void set_preferred_size(std::optional<Dimension> preferred_size);

  Dimension get_minimum_size() const;
  void set_minimum_size(std::optional<Dimension> minimum_size);

  Dimension get_maximum_size() const;
  void set_maximum_size(std::optional<Dimension> maximum_size);

  float get_alignment_x() const;
  void set_alignment_x(float value);

  float get_alignment_y();
  void set_alignment_y(float value);

  bool has_children() const {
    return not this->components.empty();
  }

  /**
   * Whether this component is attached to a window: true for a window itself,
   * and for every component that descends from one.
   */
  virtual bool is_displayable() const {
    // Every component that has been added to a Container has a parent.
    // The Window class overrides this method because it is never added to
    // a Container.
    if (auto parent = get_parent()) {
      return parent->is_displayable();
    }
    return false;
  }

  bool is_enabled() const {
    return this->enabled;
  }

  virtual void set_enabled(bool value) {
    auto old_enabled = this->enabled.value();
    this->enabled = value;
    if (old_enabled != this->enabled.value()) {
      repaint();
    }
  }

  bool is_focusable() const {
    return this->focusable;
  }

  // Whether focus traversal may stop on this component: focusable and not
  // excluded by its UI delegate.
  bool is_focus_traversable() const;

  void set_focusable(bool value);

  bool is_showing() const;

  bool is_valid() const {
    return this->flags.is_valid;
  }

  virtual bool is_validate_root() const {
    return false;
  }

  bool is_visible() const {
    return this->visible;
  }

  virtual void paint(Graphics &g);

  // Paints the face behind this component's content in `area`, expressed in
  // this component's own coordinates: the opaque background color first, then
  // the background image scaled to keep its display aspect ratio. A
  // look-and-feel's ComponentUI calls it before its own painting.
  void paint_background(Graphics &g, Rectangle const &area) const;

  virtual void paint_immediately(Rectangle const &rect) const;
  void paint_immediately(int x, int y, int width, int height) const {
    paint_immediately( { x, y, width, height });
  }

  virtual bool is_optimized_painting_enabled() const {
    return true;
  }

  virtual bool is_painting_origin() const;

  std::shared_ptr<Component> get_painting_origin() const;

  /**
   * Causes this component to be repainted as soon as possible (this is done by posting a RepaintEvent onto the system queue).
   */
  void repaint() {
    // The rectangle is given in this component's own coordinate space, so the
    // whole component is (0, 0, width, height). Passing the parent-relative
    // location here would double-translate the request up the chain.
    repaint(0, 0, get_width(), get_height());
  }

  /**
   * Repaints the specified rectangle of this component, recording it as screen
   * damage so the event loop paints it after the current event.
   *
   * @param x the x coordinate
   * @param y the y coordinate
   * @param width the width
   * @param height the height
   */
  void repaint(int x, int y, int width, int height);

  void repaint(const Rectangle &rect) {
    repaint(rect.x, rect.y, rect.width, rect.height);
  }

  virtual void request_focus(FocusEvent::Cause cause) {
    request_focus(false, true, cause);
  }

  virtual bool request_focus_in_window(FocusEvent::Cause cause) {
    return request_focus(false, false, cause);
  }

  // Captures the pointer for this component's window until
  // release_mouse_capture() is called, so a release reported outside the
  // window still reaches the pressed component. A gesture requests it on
  // MOUSE_PRESSED and releases it on MOUSE_RELEASED; hiding the window,
  // destroying the component and terminal focus loss drop it as well.
  void request_mouse_capture();
  void release_mouse_capture();

  virtual void set_visible(bool value);

  void set_location(const Point &at) {
    set_location(at.x, at.y);
  }

  virtual void set_location(int x, int y) {
    set_bounds(x, y, this->size.width, this->size.height);
  }

  void set_size(const Dimension &to) {
    set_size(to.width, to.height);
  }

  void set_size(int width, int height) {
    set_bounds(this->location.x, this->location.y, width, height);
  }

  virtual void set_bounds(int x, int y, int width, int height);

  std::shared_ptr<Layout> const& get_layout() const {
    return this->layout;
  }

  virtual void set_layout(const std::shared_ptr<Layout> &layout) {
    if (this->layout != layout) {
      this->layout = layout;
      invalidate();
    }
  }

  void invalidate() {
    this->flags.is_valid = false;
    // The size caches (see get_preferred_size, get_minimum_size and
    // get_maximum_size) depend on the layout's children (their sizes,
    // visibility, text); they are only valid while the component is valid.
    this->preferred_cache.reset();
    this->minimum_cache.reset();
    this->maximum_cache.reset();

    // A caching layout (BoxLayout, OverlayLayout) also stores the children's
    // requirements: a child whose preferred size changed -- a button given a
    // shadow, a field given columns -- must drop that cache too. The weak
    // lookup keeps the invalidate inside a constructor (set_layout) from
    // resolving a shared_ptr that does not exist yet.
    if (this->layout) {
      if (auto self = this->weak_from_this().lock()) {
        this->layout->invalidate_layout(self);
      }
    }

    // Invalidate every ancestor up to the top of the tree. The window is
    // included on purpose: Window::paint re-validates the tree only when the
    // window itself is invalid, so a relayout requested after the window was
    // already shown would otherwise be dropped until the next resize.
    if (auto parent = this->parent.lock()) {
      parent->invalidate_if_valid();
    }
  }

  void validate() {
    if (not this->flags.is_valid or descend_unconditionally_when_validating) {
      validate_tree();
    }
  }

  void revalidate();

  std::optional<Color> const& get_background_color() const {
    if (not this->background_color.has_value()) {
      if (auto parent = get_parent()) {
        return parent->get_background_color();
      }
    }
    return this->background_color;
  }

  void set_background_color(std::optional<Color> const &color) {
    this->background_color = color;
  }

  std::shared_ptr<Image const> const &get_background_image() const {
    return this->background_image;
  }

  void set_background_image(std::shared_ptr<Image const> const &image) {
    this->background_image = image;
  }

  ImageScale get_background_image_scale() const {
    return this->background_image_scale;
  }

  void set_background_image_scale(ImageScale scale) {
    this->background_image_scale = scale;
  }

  std::optional<Color> const& get_foreground_color() const {
    if (not this->foreground_color.has_value()) {
      if (auto parent = get_parent()) {
        return parent->get_foreground_color();
      }
    }
    return this->foreground_color;
  }

  void set_foreground_color(std::optional<Color> const &color) {
    this->foreground_color = color;
  }

  std::optional<Cursor> get_cursor() const {
    if (not this->cursor.has_value()) {
      if (auto parent = get_parent()) {
        return parent->get_cursor();
      }
    }
    return this->cursor;
  }

  void set_cursor(Cursor const &cursor) {
    this->cursor = cursor;
  }

  std::shared_ptr<ActionMap> get_action_map() const {
    return get_action_map(true);
  }

  void set_action_map(const std::shared_ptr<ActionMap> &action_map) {
    this->action_map = action_map;
  }

  std::shared_ptr<InputMap> get_input_map() const {
    return get_input_map(WHEN_FOCUSED, true);
  }

  std::shared_ptr<InputMap> get_input_map(InputCondition condition) {
    return get_input_map(condition, true);
  }

  void set_input_map(InputCondition condition, const std::shared_ptr<InputMap> &map);

  void reset_keyboard_actions();

  auto begin() -> decltype(this->components.begin()) {
    return this->components.begin();
  }

  auto end() -> decltype(this->components.end()) {
    return this->components.end();
  }

  auto begin() const -> decltype(this->components.begin()) {
    return this->components.begin();
  }

  auto end() const -> decltype(this->components.end()) {
    return this->components.end();
  }

  auto get_tree_lock() const -> decltype(std::unique_lock {tree_mutex}) {
    return std::unique_lock { tree_mutex };
  }

  template<typename Callable>
  auto with_tree_locked(Callable &&callable) const -> std::invoke_result_t<Callable> {
    auto lock = get_tree_lock();
    return callable();
  }

  bool can_be_focus_owner() const {
    // It is enabled, visible, focusable.
    if (is_enabled() and is_displayable() and is_visible() and is_focusable()) {
      return true;
    }
    return false;
  }

  bool is_focus_owner() const;

  // Whether this component or one of its descendants holds the keyboard
  // focus. A border chooses its focused face from this predicate.
  bool contains_focus() const;

  /**
   * Returns whether this Container is the root of a focus traversal cycle. Once focus enters a traversal cycle, typically it cannot leave
   * it via focus traversal unless one of the up- or down-cycle keys is pressed. Normal traversal is limited to this Container, and all of
   * this Container's descendants that are not descendants of inferior focus cycle roots. Note that a FocusTraversalPolicy may bend these
   * restrictions, however. For example, ContainerOrderFocusTraversalPolicy supports implicit down-cycle traversal.
   */
  virtual bool is_focus_cycle_root() const {
    return this->focus_cycle_root;
  }

  /**
   * Sets whether this Container is the root of a focus traversal cycle. Once focus enters a traversal cycle, typically it cannot leave it
   * via focus traversal unless one of the up- or down-cycle keys is pressed. Normal traversal is limited to this Container, and all of
   * this Container's descendants that are not descendants of inferior focus cycle roots.
   */
  void set_focus_cycle_root(bool focus_cycle_root) {
    this->focus_cycle_root = focus_cycle_root;
  }

  bool is_focus_cycle_root(const Component *component) const {
    if (is_focus_cycle_root() and component == this) {
      return true;
    } else {
      return get_focus_cycle_root_ancestor().get() == component;
    }
  }

  std::shared_ptr<Component> get_focus_cycle_root_ancestor() const {
    auto root_ancestor = get_parent();
    while (root_ancestor and not root_ancestor->is_focus_cycle_root()) {
      root_ancestor = root_ancestor->get_parent();
    }
    return root_ancestor;
  }

  void transfer_focus() {
    transfer_focus(false);
  }

  void transfer_focus_backward() {
    transfer_focus_backward(false);
  }

  void transfer_focus_up_cycle();

  void transfer_focus_down_cycle();

  /**
   * Whether this component paints every pixel within its bounds. A non-opaque
   * component paints only some of its pixels or none at all, letting the
   * pixels underneath show through; a component that guarantees it always
   * paints its whole area overrides this and returns true.
   */
  virtual bool is_opaque() const {
    return this->opaque;
  }

  // Whether this component fully hides what is beneath it: it paints its
  // whole bounds and is not translucent. The coverage flag alone does not say
  // that, a fading component still fills its face but shows the backdrop.
  bool is_fully_opaque() const {
    return is_opaque() and this->opacity >= 1.0;
  }

  double get_opacity() const {
    return this->opacity;
  }

  // Changes how strongly this component and its subtree show over the
  // content beneath them. A value in (0, 1) composites the subtree as one
  // group; 0 skips painting it, 1 paints it opaque.
  void set_opacity(double value) {
    value = std::clamp(value, 0.0, 1.0);
    if (this->opacity == value) {
      return;
    }
    this->opacity = value;
    repaint();
  }

  /**
   * Sets whether the component paints every pixel within its bounds. The
   * property is false by default; a component or its look-and-feel may change
   * it.
   */
  void set_opaque(bool value) {
    this->opaque = value;
  }

  bool is_focus_traversal_policy_provider() const {
    return this->focus_traversal_policy_provider;
  }

  std::shared_ptr<FocusTraversalPolicy> get_focus_traversal_policy() const;

  void set_focus_traversal_policy(const std::shared_ptr<FocusTraversalPolicy> &policy) {
    // TODO synchronize?
    this->focus_traversal_policy = policy;
  }

  template<typename Event>
  bool is_event_enabled() const {
    return is_event_enabled(event_type_v<Event>);
  }

  bool is_event_enabled(EventType event_type) const {
    return (this->event_mask & event_type) or has_event_listeners(event_type);
  }

  bool is_event_enabled(Event &e) const {
    return is_event_enabled(e.id.type);
  }

  void set_focus_traversal_keys_enabled(bool focus_traversal_keys_enabled) {
    this->focus_traversal_keys_enabled = focus_traversal_keys_enabled;
  }

  /**
   * Returns whether focus traversal keys are enabled for this Component.
   * Components for which focus traversal keys are disabled receive key
   * events for focus traversal keys. Components for which focus traversal
   * keys are enabled do not see these events; instead, the events are
   * automatically converted to traversal operations.
   */
  bool get_focus_traversal_keys_enabled() const {
    return focus_traversal_keys_enabled;
  }

  std::shared_ptr<const std::unordered_set<KeyStroke>> get_focus_traversal_keys(FocusTraversalKeys id) const;
  void set_focus_traversal_keys(FocusTraversalKeys id, const std::shared_ptr<const std::unordered_set<KeyStroke>> &keyStrokes);

  /**
   * Returns whether the specified Container is the focus cycle root of this
   * Component's focus traversal cycle. Each focus traversal cycle has only
   * a single focus cycle root and each Component which is not a Container
   * belongs to only a single focus traversal cycle.
   */
  bool is_focus_cycle_root(const std::shared_ptr<const Component> &container) const {
    return (get_focus_cycle_root_ancestor() == container);
  }

  template<typename ValueType>
  std::enable_if_t<not util::is_shared_ptr_v<ValueType>, ValueType const*> get_client_property(std::string_view const &property_name) const {
    return const_cast<Component*>(this)->get_client_property<ValueType>(property_name);
  }

  template<typename ValueType>
  std::enable_if_t<not util::is_shared_ptr_v<ValueType>, ValueType*> get_client_property(std::string_view const &property_name) {
    if (auto pos = this->client_properties.find(property_name); pos != this->client_properties.end()) {
      if (auto *value = std::any_cast<ValueType>(&pos->second)) {
        return value;
      }
    }
    return nullptr;
  }

  template<typename ValueType>
  std::enable_if_t<util::is_shared_ptr_v<ValueType>, ValueType> get_client_property(std::string_view const &property_name) const {
    if (auto pos = this->client_properties.find(property_name); pos != this->client_properties.end()) {
      if (auto *value = std::any_cast<ValueType>(&pos->second)) {
        return *value;
      }
    }
    return {};
  }

  template<typename ValueType>
  ValueType& set_client_property(const char *property_name, ValueType const &value) {
    return this->client_properties[property_name].emplace<ValueType>(value);
  }

  virtual void update_ui() {
    set_ui(create_ui());
  }

  std::shared_ptr<PopupMenu> get_component_popup_menu() const {
    if (not this->component_popup_menu and this->flags.inherits_popup_menu) {
      if (auto parent = get_parent()) {
        return parent->get_component_popup_menu();
      }
    }
    return this->component_popup_menu;
  }

  void set_component_popup_menu(const std::shared_ptr<PopupMenu> &popup_menu) {
    if (popup_menu) {
      enable_events(MOUSE_EVENT_MASK);
    }
    this->component_popup_menu = popup_menu;
  }

  // A component without a menu of its own offers its ancestors' menus on the
  // popup trigger. Off by default, so a button inside a panel that has a
  // context menu keeps the panel's menu out of itself unless the program asks
  // for it. Turning it on makes the component a mouse event target, or the
  // trigger would never reach it.
  void set_inherits_popup_menu(bool value) {
    if (value) {
      enable_events(MOUSE_EVENT_MASK);
    }
    this->flags.inherits_popup_menu = value;
  }

  bool get_inherits_popup_menu() const {
    return this->flags.inherits_popup_menu;
  }

  // Opens the component's context menu (its own, or the nearest ancestor's
  // when it inherits one) at the component's local (x, y) -- the mouse
  // position for a popup trigger, the caret for the keyboard one (see
  // get_popup_menu_location). A no-op when the component has no menu to show.
  void show_component_popup_menu(int x, int y);

  void show_component_popup_menu(const Point &p) {
    show_component_popup_menu(p.x, p.y);
  }

  // Where the keyboard's popup trigger opens the component's context menu: a
  // text component shows its menu at the caret cell, everything else at its
  // top-left corner.
  virtual Point get_popup_menu_location() const {
    return { 0, 0 };
  }

  std::string const& get_tool_tip_text() const {
    return this->tool_tip_text;
  }

  void set_tool_tip_text(std::string const &tool_tip_text);

  std::shared_ptr<Window> get_containing_window() const;

  std::unique_ptr<Graphics> get_graphics() const;
};

template<typename BaseComponent, typename ... Events>
using ComponentExtension = EventSourceExtension<BaseComponent, Events...>;

template<typename T, typename ... Args>
requires (is_component_v<T> )
inline auto make_component(Args &&... args) noexcept (false) {
  // A component whose constructor is not public names make_component as the
  // friend that may call it; std::make_shared cannot.
  auto component = std::shared_ptr<T> { new T(std::forward<Args>(args)...) };
  component->init();
  return component;
}

/**
 * Convert a point from a screen coordinates to a component's coordinate system
 */
Point convert_point_from_screen(int x, int y, std::shared_ptr<Component> to);
inline Point convert_point_from_screen(Point const &p, std::shared_ptr<Component> const &to) {
  return convert_point_from_screen(p.x, p.y, to);
}

/**
 * Convert a point from a component's coordinate system to screen coordinates.
 */
Point convert_point_to_screen(int x, int y, std::shared_ptr<Component> from);
inline Point convert_point_to_screen(Point const &p, std::shared_ptr<Component> const &from) {
  return convert_point_to_screen(p.x, p.y, from);
}

Point convert_point(Point const &p, std::shared_ptr<Component> from, std::shared_ptr<Component> to);

}

#include <tui++/Screen.h>
