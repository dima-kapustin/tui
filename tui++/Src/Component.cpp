#include <tui++/Border.h>
#include <tui++/Window.h>
#include <tui++/Graphics.h>
#include <tui++/Component.h>
#include <tui++/ActionMap.h>
#include <tui++/ComponentInputMap.h>
#include <tui++/FocusTraversalPolicy.h>
#include <tui++/Image.h>
#include <tui++/InputMap.h>
#include <tui++/KeyStroke.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/PopupMenu.h>
#include <tui++/PopupWindow.h>
#include <tui++/ToolTipManager.h>
#include <tui++/KeyboardManager.h>
#include <tui++/DefaultFocusTraversalPolicy.h>

#include <tui++/Screen.h>

#include <tui++/util/log.h>
#include <tui++/util/typeid.h>

#include <format>
#include <string>
#include <typeinfo>

namespace tui {

/**
 * Convert a point from a screen coordinates to a component's coordinate system
 */
Point convert_point_from_screen(int x, int y, std::shared_ptr<Component> to) {
  do {
    x -= to->get_x();
    y -= to->get_y();
    to = to->get_parent();
  } while (to);
  return {x, y};
}

/**
 * Convert a point from a component's coordinate system to screen coordinates.
 */
Point convert_point_to_screen(int x, int y, std::shared_ptr<Component> from) {
  while (from) {
    x += from->get_x();
    y += from->get_y();
    from = from->get_parent();
  }
  return {x, y};
}

Point convert_point(Point const &p, std::shared_ptr<Component> from, std::shared_ptr<Component> to) {
  if (not from) {
    from = to->get_containing_window();
    if (not from) {
      throw std::runtime_error("Source component not connected to component tree hierarchy");
    }
  }
  if (not to) {
    to = from->get_containing_window();
    if (not to) {
      throw std::runtime_error("Destination component not connected to component tree hierarchy");
    }
  }
  return convert_point_from_screen(convert_point_to_screen(p, from), to);
}

std::recursive_mutex Component::tree_mutex;
bool Component::descend_unconditionally_when_validating = false;

namespace {

// The keyboard shortcuts that open a context menu: Shift+F10 (the classic
// chord the menu bar's F10 must not swallow) and the dedicated context-menu
// key where the terminal reports it.
bool is_popup_menu_key(KeyEvent const &e) {
  if (e.id != KeyEvent::KEY_PRESSED or e.consumed) {
    return false;
  }
  return e.get_key_code() == KeyEvent::VK_F10 and bool(e.modifiers & InputEvent::SHIFT_DOWN);
}

}

void Component::show_component_popup_menu(int x, int y) {
  if (auto popup_menu = get_component_popup_menu()) {
    // The invoker is this component: the menu is placed relative to it, and
    // the press that triggered the menu cannot reach through it (the event
    // was consumed by caller -- see dispatch_event). The flag marks the menu
    // as a context menu for the menu system, which drives it (keyboard
    // navigation, click-outside dismissal) while a widget's own dropdown is
    // left alone.
    popup_menu->set_context_menu(true);
    popup_menu->show(shared_from_this(), x, y);
  }
}

Component::~Component() {
  this->release_mouse_capture();
}

void Component::init() {
  update_ui();
}

void Component::paint_component(Graphics &g) {
  if (this->ui) {
    this->ui->update(g, shared_from_this());
  }
}

void Component::paint_border(Graphics &g) {
  if (this->border) {
    this->border->paint_border(*this, g, 0, 0, get_width(), get_height());
  }
}

void Component::paint_children(Graphics &g) {
  auto lock = get_tree_lock();
  if (not this->components.empty()) {
    auto i = this->components.size() - 1;
    if (this->painting_child and this->painting_child->is_fully_opaque()) {
      do {
        if (this->painting_child == this->components[i].get()) {
          break;
        }
      } while (i-- != 0);
    }

    auto clip_bounds = Rectangle { };
    auto check_siblings = not is_optimized_painting_enabled();
    if (check_siblings) {
      clip_bounds = g.get_clip_rect();
      if (clip_bounds.empty()) {
        clip_bounds.set(0, 0, get_width(), get_height());
      }
    }

    do {
      if (auto &&c = this->components[i]; c and c->is_visible()) {
        auto bounds = c->get_bounds();
        if (g.hit_clip_rect(bounds)) {
          if (check_siblings and i != 0) {
            if (get_obscured_state(i, bounds & clip_bounds) == ObscuredState::COMPLETELY_OBSCURED) {
              continue;
            }
          }

          auto opacity = c->get_opacity();
          if (opacity <= 0) {
            continue;
          }

          auto &&cg = g.create(bounds);
          cg->set_foreground_color(c->get_foreground_color());
          // cg->set_font(c->get_font());
          if (opacity < 1) {
            g.push_opacity(bounds, opacity);
          }
          c->paint(*cg);
          if (opacity < 1) {
            g.pop_opacity();
          }
        }
      }
    } while (i-- != 0);
  }
}

void Component::paint(Graphics &g) {
  if (not this->size.empty()) {
    paint_component(g);
    paint_border(g);
    paint_children(g);
  }
}

void Component::paint_background(Graphics &g, Rectangle const &area) const {
  if (area.empty()) {
    return;
  }
  if (this->is_opaque()) {
    g.set_background_color(this->get_background_color());
    if (this->corner_radius > 0) {
      g.fill_rounded_rect(area);
    } else {
      g.fill_rect(area);
    }
  }
  if (auto const &image = this->background_image.value()) {
    auto const target = fit_image(*image, area, this->background_image_scale.value(), screen.get_unit_aspect_ratio());
    if (not target.empty()) {
      // A child context crops the image to the face (a button's face is inset
      // from its shadow's room); the background color is what a sample with
      // alpha composites against on a cell screen.
      auto image_graphics = g.create(area);
      image_graphics->set_background_color(this->get_background_color());
      image_graphics->draw_image(*image, target.x - area.x, target.y - area.y, target.width, target.height);
    }
  }
}

void Component::repaint(int x, int y, int width, int height) {
  repaint_from(x, y, width, height, shared_from_this());
}

void Component::repaint_from(int x, int y, int width, int height, const std::shared_ptr<Component> &source) {
  // The request needs to be translated to parent coordinates since
  // a parent native container provides the actual repaint services.
  // Additionally, the request is restricted to the bounds of the component.
  if (auto parent = this->parent.lock()) {
    if (x < 0) {
      width += x;
      x = 0;
    }
    if (y < 0) {
      height += y;
      y = 0;
    }

    int pwidth = (width > this->size.width) ? this->size.width : width;
    int pheight = (height > this->size.height) ? this->size.height : height;

    if (pwidth <= 0 or pheight <= 0) {
      return;
    }

    int px = this->location.x + x;
    int py = this->location.y + y;
    parent->repaint_from(px, py, pwidth, pheight, source);
  } else if (is_visible() and width > 0 and height > 0) {
    // A top-level window: it has no parent to repaint it, so the screen takes
    // that role. The request is recorded as a damaged screen region (in screen
    // coordinates), and the event loop repaints the union of the requests
    // after the current event.
    auto pwidth = (width > this->size.width) ? this->size.width : width;
    auto pheight = (height > this->size.height) ? this->size.height : height;
    if (pwidth <= 0 or pheight <= 0) {
      return;
    }
    auto at = get_display_origin().value_or(this->location);
    screen.add_damage(at.x + x, at.y + y, pwidth, pheight, source);
  }
}

void Component::enable_events(EventTypeMask event_mask) {
  this->event_mask |= event_mask;

  if (auto window = get_containing_window()) {
    window->enable_events_for_dispatching(event_mask);
  }
}

void Component::disable_events(EventTypeMask event_mask) {
  this->event_mask &= ~event_mask;
}

bool Component::is_request_focus_accepted(bool temporary, bool focused_window_change_allowed, FocusEvent::Cause cause) {
  if (not is_focusable() or not is_visible()) {
    // TODO
//    if (focusLog.isLoggable(PlatformLogger.Level.FINEST)) {
//      focusLog.finest("Not focusable or not visible");
//    }
    return false;
  }

  auto window = get_containing_window();
  if (not window or not window->is_focusable_window()) {
    // TODO
//    if (focusLog.isLoggable(PlatformLogger.Level.FINEST)) {
//      focusLog.finest("Component doesn't have toplevel");
//    }
    return false;
  }

  // We have passed all regular checks for focus request,
  // now let's call RequestFocusController and see what it says.
  auto focus_owner = KeyboardFocusManager::single->get_most_recent_focus_owner(window);
  if (not focus_owner) {
    // sometimes most recent focus owner may be null, but focus owner is not
    // e.g. we reset most recent focus owner if user removes focus owner
    focus_owner = KeyboardFocusManager::single->get_focus_owner();
    if (focus_owner and focus_owner->get_containing_window() != window) {
      focus_owner = nullptr;
    }
  }

  if (focus_owner.get() == this or not focus_owner) {
    // Controller is supposed to verify focus transfers and for this it
    // should know both from and to components.  And it shouldn't verify
    // transfers from when these components are equal.

    // TODO
//    if (focusLog.isLoggable(PlatformLogger.Level.FINEST)) {
//      focusLog.finest("focus owner is null or this");
//    }
    return true;
  }

  if (cause == FocusEvent::Cause::ACTIVATION) {
    // we shouldn't call RequestFocusController in case we are
    // in activation.  We do request focus on component which
    // has got temporary focus lost and then on component which is
    // most recent focus owner.  But most recent focus owner can be
    // changed by requestFocusXXX() call only, so this transfer has
    // been already approved.
    // TODO
//    if (focusLog.isLoggable(PlatformLogger.Level.FINEST)) {
//      focusLog.finest("cause is activation");
//    }
    return true;
  }

  // TODO
//  bool ret = Component.requestFocusController.acceptRequestFocus(focus_owner, this, temporary, focusedWindowChangeAllowed, cause);
//  if (focusLog.isLoggable(PlatformLogger.Level.FINEST)) {
//    focusLog.finest("RequestFocusController returns {0}", ret);
//  }
//
//  return ret;
  return true;
}

bool Component::is_focus_owner() const {
  return KeyboardFocusManager::single->get_focus_owner().get() == this;
}

bool Component::is_focus_traversable() const {
  return is_focusable() and (not this->ui or this->ui->is_focus_traversable(shared_from_this()));
}

bool Component::request_focus(bool temporary, bool focused_window_change_allowed, FocusEvent::Cause cause) {
  // 1) Check if the event being dispatched is a system-generated mouse event.
  if (auto current_event = screen.get_event_queue().get_current_event(); current_event and current_event->system_generated) {
    if (auto mouse_event = std::dynamic_pointer_cast<MousePressEvent>(current_event)) {
      // 2) Sanity check: if the mouse event component source belongs to the same containing window.
      auto source = mouse_event->component();
      if (not source or source->get_containing_window() == get_containing_window()) {
        log_focus_ln("requesting focus by mouse event \"in window\"");

        // If both the conditions are fulfilled the focus request should be strictly
        // bounded by the toplevel window. It's assumed that the mouse event activates
        // the window (if it wasn't active) and this makes it possible for a focus
        // request with a strong in-window requirement to change focus in the bounds
        // of the toplevel. If, by any means, due to asynchronous nature of the event
        // dispatching mechanism, the window happens to be natively inactive by the time
        // this focus request is eventually handled, it should not re-activate the
        // toplevel. Otherwise the result may not meet user expectations. See 6981400.
        focused_window_change_allowed = false;
      }
    }
  }

  if (not is_request_focus_accepted(temporary, focused_window_change_allowed, cause)) {
    // TODO
//    if (focusLog.isLoggable(PlatformLogger.Level.FINEST)) {
//      focusLog.finest("requestFocus is not accepted");
//    }
    return false;
  }

  // Update most-recent map
  KeyboardFocusManager::single->set_most_recent_focus_owner(shared_from_this());

  auto window = shared_from_this();
  while (not std::dynamic_pointer_cast<Window>(window)) {
    if (not window->is_visible()) {
      // TODO
//      if (focusLog.isLoggable(PlatformLogger.Level.FINEST)) {
//        focusLog.finest("component is recursively invisible");
//      }
      return false;
    }
    window = window->get_parent();
  }

  // Focus this Component
  return KeyboardFocusManager::single->request_focus(shared_from_this(), temporary, focused_window_change_allowed, cause);
}

std::shared_ptr<Component> Component::get_next_focus_candidate() const {
  auto root_ancestor = get_traversal_root();
  auto comp = const_cast<Component*>(this)->shared_from_this();
  while (root_ancestor and not (root_ancestor->is_showing() and root_ancestor->can_be_focus_owner())) {
    comp = root_ancestor;
    root_ancestor = comp->get_focus_cycle_root_ancestor();
  }

  // TODO
//    if (focusLog.isLoggable(PlatformLogger.Level.FINER)) {
//        focusLog.finer("comp = " + comp + ", root = " + rootAncestor);
//    }

  std::shared_ptr<Component> candidate;
  if (root_ancestor) {
    auto policy = root_ancestor->get_focus_traversal_policy();
    auto to_focus = policy->get_component_after(root_ancestor, comp);
    // TODO
//      if (focusLog.isLoggable(PlatformLogger.Level.FINER)) {
//        focusLog.finer("component after is " + toFocus);
//      }
    if (not to_focus) {
      to_focus = policy->get_default_component(root_ancestor);
      // TODO
//        if (focusLog.isLoggable(PlatformLogger.Level.FINER)) {
//          focusLog.finer("default component is " + toFocus);
//        }
    }
    candidate = to_focus;
  }
  // TODO
//    if (focusLog.isLoggable(PlatformLogger.Level.FINER)) {
//      focusLog.finer("Focus transfer candidate: " + candidate);
//    }
  return candidate;
}

bool Component::transfer_focus(bool clear_on_failure) {
  // TODO
//  if (focusLog.isLoggable(PlatformLogger.Level.FINER)) {
//      focusLog.finer("clearOnFailure = " + clearOnFailure);
//  }
  auto to_focus = get_next_focus_candidate();
  auto result = false;
  if (to_focus and not to_focus->is_focus_owner() and to_focus != shared_from_this()) {
    result = to_focus->request_focus_in_window(FocusEvent::Cause::TRAVERSAL_FORWARD);
  }
  if (not result and clear_on_failure) {
    // TODO
//      if (focusLog.isLoggable(PlatformLogger.Level.FINER)) {
//          focusLog.finer("clear global focus owner");
//      }
    KeyboardFocusManager::single->clear_focus_owner();
  }
  return result;
}

bool Component::transfer_focus_backward(bool clear_on_failure) {
  auto root_ancestor = get_traversal_root();
  auto comp = shared_from_this();
  while (root_ancestor and not (root_ancestor->is_showing() and root_ancestor->can_be_focus_owner())) {
    comp = root_ancestor;
    root_ancestor = comp->get_focus_cycle_root_ancestor();
  }
  auto result = false;
  if (root_ancestor) {
    auto policy = root_ancestor->get_focus_traversal_policy();
    auto to_focus = policy->get_component_before(root_ancestor, comp);
    if (not to_focus) {
      to_focus = policy->get_default_component(root_ancestor);
    }
    if (to_focus) {
      result = to_focus->request_focus_in_window(FocusEvent::Cause::TRAVERSAL_BACKWARD);
    }
  }
  if (not result and clear_on_failure) {
    log_focus_ln("clear global focus owner");
    KeyboardFocusManager::single->clear_focus_owner();
  }
//  log_focus_ln("returning result: " << result);
  return result;
}

void Component::transfer_focus_up_cycle() {
  auto root_ancestor = get_focus_cycle_root_ancestor();
  while (root_ancestor and not (root_ancestor->is_showing() and root_ancestor->is_focusable() and root_ancestor->is_enabled())) {
    root_ancestor = root_ancestor->get_focus_cycle_root_ancestor();
  }

  if (root_ancestor) {
    auto root_ancestor_root_ancestor = root_ancestor->get_focus_cycle_root_ancestor();
    auto fcr = root_ancestor_root_ancestor ? root_ancestor_root_ancestor : root_ancestor;

    KeyboardFocusManager::single->set_current_focus_cycle_root(fcr);
    root_ancestor->request_focus(FocusEvent::Cause::TRAVERSAL_UP);
  } else {
    if (auto window = get_containing_window()) {
      if (auto to_focus = window->get_focus_traversal_policy()->get_default_component(window)) {
        KeyboardFocusManager::single->set_current_focus_cycle_root(window);
        to_focus->request_focus(FocusEvent::Cause::TRAVERSAL_UP);
      }
    }
  }
}

void Component::transfer_focus_down_cycle() {
  if (is_focus_cycle_root()) {
    KeyboardFocusManager::single->set_current_focus_cycle_root(shared_from_this());
    if (auto to_focus = get_focus_traversal_policy()->get_default_component(shared_from_this())) {
      to_focus->request_focus(FocusEvent::Cause::TRAVERSAL_DOWN);
    }
  }
}

std::shared_ptr<Window> Component::get_containing_window() const {
  for (auto component = const_cast<Component*>(this)->shared_from_this();; component = component->get_parent()) {
    if (auto window = std::dynamic_pointer_cast<Window>(component)) {
      return window;
    } else if (not component) {
      break;
    }
  }
  return {};
}

bool Component::process_key_bindings(KeyEvent &e) {
  // A release ends a held key; it never names an action a second time.
  if (e.id == KeyEvent::KEY_RELEASED) {
    return false;
  }
  auto const ks = [&e]() -> KeyStroke {
    if (e.id == KeyEvent::KEY_TYPED) {
      return {e.get_key_char()};
    } else {
      return {e.get_key_code(), e.modifiers};
    }
  }();

  if (process_key_binding(ks, e, WHEN_FOCUSED)) {
    return true;
  }

  auto parent = get_parent();
  for (; parent and not std::dynamic_pointer_cast<Window>(parent); parent = parent->get_parent()) {
    if (parent->process_key_binding(ks, e, WHEN_ANCESTOR_OF_FOCUSED_COMPONENT)) {
      return true;
    }
  }

  if (parent) {
    return process_key_bindings_for_all_components(e, parent);
  }
  return false;
}

bool Component::process_key_binding(const KeyStroke &ks, KeyEvent &e, InputCondition condition) {
  if (is_enabled()) {
    if (auto input_map = get_input_map(condition, false); input_map and this->action_map) {
      if (auto binding = input_map->at(ks); binding.has_value()) {
        if (auto action = this->action_map->at(binding.value())) {
          return notify_action(action, ks, e, shared_from_this());
        }
      }
    }
  }
  return false;
}

bool Component::notify_action(const std::shared_ptr<Action> &action, const KeyStroke &ks, KeyEvent &e, const std::shared_ptr<Component> &sender) {
  if (not action or not action->accept(sender)) {
    return false;
  }

  auto action_command = action->get_action_command();
  // The command the ActionEvent carries. An action of its own may name one;
  // failing that the stroke's character is the command (a binding on a plain
  // key), and failing that the action's name -- the key it is registered
  // under -- stands in, so a look-and-feel action bound to a non-typing
  // stroke (a button's Space) still fires.
  if (action_command.empty()) {
    if (e.get_key_char() != KeyEvent::CHAR_UNDEFINED) {
      action_command = e.get_key_char();
    } else {
      action_command = action->get_name();
    }
  }
  auto event = ActionEvent { sender, action_command, e.modifiers, e.when };
  action->action_performed(event);
  return true;
}

bool Component::process_key_bindings_for_all_components(KeyEvent &e, std::shared_ptr<Component> container) {
  while (true) {
    if (KeyboardManager::single->fire_keyboard_action(e, container)) {
      return true;
    }

    if (auto popup_window = std::dynamic_pointer_cast<PopupWindow>(container)) {
      container = popup_window->get_owner();
    } else {
      return false;
    }
  }
}

bool Component::is_showing() const {
  if (this->visible) {
    if (this->display_origin) {
      return true;
    }
    if (auto parent = this->parent.lock()) {
      return parent->is_showing();
    }
    return get_containing_window() != nullptr;
  }
  return false;
}

bool Component::is_window(const std::shared_ptr<const Component> &component) {
  return is_a<Window>(component);
}

void Component::assert_adding_none_window(const std::shared_ptr<const Component> &c) noexcept (false) {
  if (is_window(c)) {
    throw std::runtime_error("Adding a window to a container");
  }
}

void Component::assert_adding_none_cyclic(const std::shared_ptr<const Component> &c) noexcept (false) {
  for (auto parent = shared_from_this(); parent; parent = parent->get_parent()) {
    if (parent == c) {
      throw std::runtime_error("Adding component's parent to itself");
    }
  }
}

void Component::add_impl(const std::shared_ptr<Component> &c, const Constraints &constraints, int z_order) noexcept (false) {
  if (z_order > (int) this->components.size() or (z_order < 0 and z_order != -1)) {
    throw std::runtime_error("Illegal component position");
  }

  assert_adding_none_window(c);
  assert_adding_none_cyclic(c);

  // Reparent the component
  if (auto parent = c->get_parent()) {
    parent->remove(c);
    if (z_order > (int) this->components.size()) {
      throw std::runtime_error("Illegal component position");
    }
  }

  if (z_order == -1) {
    this->components.emplace_back(c);
  } else {
    this->components.emplace(std::next(this->components.begin(), z_order), c);
  }

  c->set_parent(shared_from_this());

  invalidate();

  if (is_displayable()) {
    c->add_notify();
  }

  if (this->layout) {
    this->layout->add_layout_component(c, constraints);
  }

  if (is_event_enabled(EventType::CONTAINER)) {
    fire_event<ContainerEvent>(shared_from_this(), ContainerEvent::COMPONENT_ADDED, c);
  }

  c->create_hierarchy_events(HierarchyEvent::PARENT_CHANGED, c, shared_from_this());
}

// The client property a component tracks the window-wide strokes it has
// registered with the KeyboardManager under.
constexpr auto WHEN_IN_FOCUSED_WINDOW_BINDINGS_KEY = "when-in-focused-window";

void Component::add_notify() {
  if (auto window = get_containing_window()) {
    window->enable_events_for_dispatching(get_event_listener_mask() | this->event_mask);
  }

  for (auto &&component : this->components) {
    component->add_notify();
  }
}

void Component::remove_notify() {
  KeyboardFocusManager::single->clear_most_recent_focus_owner(shared_from_this());
  if (KeyboardFocusManager::single->get_permanent_focus_owner() == shared_from_this()) {
    KeyboardFocusManager::single->set_permanent_focus_owner(nullptr);
  }

  // The strokes this component registered through its window's input map go
  // with it.
  unregister_with_keyboard_manager();
}

void Component::remove(const std::shared_ptr<Component> &c) {
  if (auto index = get_component_index(c.get()); index != npos) {
    remove(index);
  }
}

void Component::remove(size_t index) {
  if (index < this->components.size()) {
    auto c = this->components[index];
    if (is_displayable()) {
      c->remove_notify();
    }

    if (this->layout) {
      this->layout->remove_layout_component(c);
    }

    c->set_parent(nullptr);
    this->components.erase(std::next(this->components.begin(), index));

    invalidate_if_valid();

    if (is_event_enabled(EventType::HIERARCHY)) {
      fire_event<HierarchyEvent>(shared_from_this(), HierarchyEvent::DISPLAYABILITY_CHANGED, shared_from_this(), get_parent());
    }
  }
}

unsigned Component::next_log_id() {
  static auto next = 0u;
  return ++next;
}

std::string Component::describe(std::string const &label) const {
  return std::format("{}({})", util::demangle(typeid(*this).name()), label);
}

std::string Component::to_string() const {
  // An explicit name reads better than the raw type; without one the
  // per-instance id keeps same-type components apart.
  auto label = this->name.empty() ? "id=" + std::to_string(this->log_id) : this->name;
  return describe(label);
}

void Component::dispatch_event(Event &e) {
  log_event_ln(to_string() << ": " << e);

  if (not e.is_being_dispatched_by_focus_manager) {
    if (KeyboardFocusManager::single->dispatch_event(e)) {
      return;
    }
  }

  log_focus_if_ln(dynamic_cast<FocusEvent*>(&e), *dynamic_cast<FocusEvent*>(&e));

  if (auto key_event = dynamic_cast<KeyEvent*>(&e)) {
    if (not key_event->consumed) {
      // Focus traversal keys are decided by the component that holds the
      // focus, not by the window the event was posted to. The owner's focus
      // traversal keys decide whether Tab moves the focus or belongs to the
      // component itself (the text area disables them, so Tab inserts a tab
      // char in the document instead of leaving the editor).
      auto anchor = shared_from_this();
      if (auto owner = KeyboardFocusManager::single->get_focus_owner(); owner and owner->get_containing_window() == get_containing_window()) {
        anchor = owner;
      }
      KeyboardFocusManager::single->process_key_event(anchor, *key_event);
      if (key_event->consumed) {
        return;
      }
    }
  }

  screen.notify_listeners(e);

  if (is_event_enabled(e)) {
    base::process_event(e);
  }

  // The wheel is offered innermost-first: a component that did not consume it
  // passes it to the nearest ancestor that handles wheels, so a nested scroll
  // pane scrolls before the pane around it and chains at its limit.
  if (auto mouse_wheel_event = dynamic_cast<MouseWheelEvent*>(&e); mouse_wheel_event and not mouse_wheel_event->consumed) {
    dispatch_mouse_wheel_to_ancestor(*mouse_wheel_event);
  }

  if (auto press = dynamic_cast<MousePressEvent*>(&e); press and press->is_popup_trigger) {
    // The popup trigger: the component's context menu -- its own, or an
    // ancestor's when it inherits one -- opens at the mouse. Listeners saw the
    // event first, but the trigger is a gesture of its own: the caret a text
    // component places on the press (which consumes the event) must not keep
    // the menu away, or the standard text popup would never open. A program
    // that wants no menu clears the component's popup menu; a menu another
    // component opened is dismissed by the press on the way in (see
    // MenuKeyboardManager::handle_mouse_pressed).
    show_component_popup_menu(press->x, press->y);
    press->consume();
  }

  // The focus owner's input maps come last: its WHEN_FOCUSED bindings and the
  // WHEN_ANCESTOR_OF_FOCUSED_COMPONENT bindings of the components above it --
  // the window runs them on the owner's behalf, because the framework posts
  // key events to windows, not to the focus owner. Consulting them after the
  // window's listeners keeps a key that a component handles directly with that
  // component (the text family registers itself on its window while it is
  // displayable); the input maps only ever claim strokes nobody else has taken.
  if (auto key_event = dynamic_cast<KeyEvent*>(&e); key_event and not key_event->consumed and key_event->id != KeyEvent::KEY_RELEASED and is_window(shared_from_this())) {
    if (auto owner = KeyboardFocusManager::single->get_focus_owner(); owner and owner.get() != this and owner->get_containing_window() == get_containing_window()) {
      // The keyboard's popup trigger (Shift+F10) opens the context menu of the
      // component that has the focus, at its caret where it has one. It is
      // offered before the input maps, so a component's own binding can still
      // claim the stroke by consuming it in a listener.
      if (is_popup_menu_key(*key_event) and owner->get_component_popup_menu()) {
        owner->show_component_popup_menu(owner->get_popup_menu_location());
        key_event->consume();
        return;
      }
      key_event->consumed = owner->process_key_bindings(*key_event);
    } else {
      // Nothing in this window holds the focus: the window-wide bindings are
      // offered to it all the same (the root pane answers them as the fallback
      // focus owner).
      key_event->consumed = process_key_bindings_for_all_components(*key_event, shared_from_this());
    }
  }
}

void Component::request_mouse_capture() {
  auto window = get_containing_window();
  if (not window) {
    return;
  }
  screen.set_mouse_capture(window);
  this->mouse_capture_window = window;
}

void Component::release_mouse_capture() {
  // Only touch the screen for a window that is still alive: a component that
  // outlives its window (a torn-down screen) has nothing left to release.
  if (auto window = this->mouse_capture_window.lock()) {
    if (screen.get_mouse_capture() == window) {
      screen.set_mouse_capture({ });
    }
  }
  this->mouse_capture_window.reset();
}

bool Component::dispatch_mouse_wheel_to_ancestor(MouseWheelEvent &e) {
  auto x = e.x + get_x();
  auto y = e.y + get_y();

  auto lock = get_tree_lock();
  auto ancestor = get_parent();
  while (ancestor and not ancestor->is_event_enabled(EventType::MOUSE_WHEEL)) {
    x += ancestor->get_x();
    y += ancestor->get_y();

    if (is_window(ancestor)) {
      break;
    }
    ancestor = ancestor->get_parent();
  }

  if (ancestor and ancestor->is_event_enabled(EventType::MOUSE_WHEEL)) {
    auto new_event = make_event<MouseWheelEvent>(ancestor, e.modifiers, x, y, e.wheel_rotation, e.when);
    // Dispatching to the ancestor runs its own listeners first and forwards
    // further up itself when they leave the event unconsumed.
    ancestor->dispatch_event(new_event);
    if (new_event.consumed) {
      e.consumed = true;
    }
    return true;
  }
  return false;
}

std::shared_ptr<FocusTraversalPolicy> Component::get_focus_traversal_policy() const {
  if (not is_focus_traversal_policy_provider() and not is_focus_cycle_root()) {
    return {};
  } else if (this->focus_traversal_policy) {
    return this->focus_traversal_policy;
  } else if (auto root_ancestor = get_focus_cycle_root_ancestor()) {
    return root_ancestor->get_focus_traversal_policy();
  } else {
    return KeyboardFocusManager::single->get_default_focus_traversal_policy();
  }
}

std::shared_ptr<const std::unordered_set<KeyStroke>> Component::get_focus_traversal_keys(FocusTraversalKeys id) const {
  // A component with no explicit traversal keys inherits the keys of its
  // ancestors and ultimately the KeyboardFocusManager's defaults.
  std::shared_ptr<const std::unordered_set<KeyStroke>> keyStrokes;
  if (size_t(id) < this->focus_traversal_keys.size()) {
    keyStrokes = this->focus_traversal_keys[size_t(id)];
  }

  if (keyStrokes) {
    return keyStrokes;
  } else if (auto parent = get_parent()) {
    return parent->get_focus_traversal_keys(id);
  } else {
    return KeyboardFocusManager::single->get_default_focus_traversal_keys(id);
  }
}

void Component::set_focus_traversal_keys(FocusTraversalKeys id, const std::shared_ptr<const std::unordered_set<KeyStroke>> &keyStrokes) {
  this->focus_traversal_keys.resize(std::max(this->focus_traversal_keys.size(), size_t(id)));
  if (keyStrokes) {
    for (auto &&keyStroke : *keyStrokes) {
      for (auto &&keys : this->focus_traversal_keys) {
        if (keys and keys->contains(keyStroke)) {
          throw std::runtime_error("focus traversal keys must be unique for a Component");
        }
      }
    }
  }
}

void Component::event_listener_mask_updated(const EventTypeMask &removed, const EventTypeMask &added) {
  if (auto window = get_containing_window()) {
    window->enable_events_for_dispatching(added);
  }
}

void Component::set_visible(bool value) {
  if (value) {
    show();
  } else {
    hide();
  }
}

void Component::show() {
  if (not this->visible) {
    auto lock = get_tree_lock();
    this->visible = true;
    create_hierarchy_events(HierarchyEvent::SHOWING_CHANGED, shared_from_this(), get_parent());
    repaint();

    fire_event<ComponentEvent>(shared_from_this(), ComponentEvent::COMPONENT_SHOWN);

    if (auto parent = get_parent()) {
      parent->invalidate();
    }
  }
}

void Component::hide() {
  if (this->visible) {
    clear_current_focus_cycle_root_on_hide();
    clear_most_recent_focus_owner_on_hide();

    auto lock = get_tree_lock();
    this->visible = false;
    if (contains_focus() /*TODO and KeyboardFocusManager::single->is_auto_focus_transfer_enabled()*/) {
      transfer_focus(true);
    }
    create_hierarchy_events(HierarchyEvent::SHOWING_CHANGED, shared_from_this(), get_parent());
    repaint();

    fire_event<ComponentEvent>(shared_from_this(), ComponentEvent::COMPONENT_HIDDEN);

    if (auto parent = get_parent()) {
      parent->invalidate();
    }
  }
}

bool Component::contains_focus() const {
  return is_parent_of(KeyboardFocusManager::single->get_focus_owner());
}

bool Component::is_parent_of(std::shared_ptr<Component> component) const {
  auto lock = get_tree_lock();
  while (component and component.get() != this and not is_window(component)) {
    component = component->get_parent();
  }
  return (component.get() == this);
}

void Component::clear_current_focus_cycle_root_on_hide() {
  auto focus_cycle_root = KeyboardFocusManager::single->get_current_focus_cycle_root();
  if (this == focus_cycle_root.get() or is_parent_of(focus_cycle_root)) {
    KeyboardFocusManager::single->set_current_focus_cycle_root(nullptr);
  }
}

void Component::clear_most_recent_focus_owner_on_hide() {
  auto lock = get_tree_lock();
  if (auto window = get_containing_window()) {
    auto focus_owner = KeyboardFocusManager::single->get_most_recent_focus_owner(window);
    auto reset = ((focus_owner.get() == this) or is_parent_of(focus_owner));
    auto storedComp = window->get_temporary_lost_component();
    if (is_parent_of(storedComp) or storedComp.get() == this) {
      window->set_temporary_lost_component(nullptr);
    }

    if (reset) {
      KeyboardFocusManager::single->set_most_recent_focus_owner(window, nullptr);
    }
  }
}

void Component::create_hierarchy_events(HierarchyEvent::Type type, const std::shared_ptr<Component> &changed, const std::shared_ptr<Component> &changed_parent) {
  for (auto &&c : this->components) {
    c->create_hierarchy_events(type, changed, changed_parent);
  }
  fire_event<HierarchyEvent>(shared_from_this(), type, changed, changed_parent);
}

void Component::create_hierarchy_bounds_events(HierarchyBoundsEvent::Type type, const std::shared_ptr<Component> &changed, const std::shared_ptr<Component> &changed_parent) {
  for (auto &&c : this->components) {
    c->create_hierarchy_bounds_events(type, changed, changed_parent);
  }
  fire_event<HierarchyBoundsEvent>(shared_from_this(), type, changed, changed_parent);
}

void Component::create_child_hierarchy_events(HierarchyEvent::Type type) {
  auto self = shared_from_this();
  auto parent = get_parent();
  for (auto &&c : self->components) {
    c->create_hierarchy_events(type, self, parent);
  }
}

void Component::create_child_hierarchy_bounds_events(HierarchyBoundsEvent::Type type) {
  auto self = shared_from_this();
  auto parent = get_parent();
  for (auto &&c : self->components) {
    c->create_hierarchy_bounds_events(type, self, parent);
  }
}

Component::MouseHit Component::find_mouse_event_target(Rectangle const &cell) const {
  auto accept = [](const Component *c) -> bool {
    return (c->event_mask & MOUSE_EVENT_MASK) or (c->get_event_listener_mask() & MOUSE_EVENT_MASK);
  };

  std::unique_lock lock(this->tree_mutex);

  auto best = MouseHit { };
  for (auto &&child : this->components) {
    if (not child->visible) {
      continue;
    }
    auto local = Rectangle { cell.x - child->get_x(), cell.y - child->get_y(), cell.width, cell.height };
    auto overlap = local & Rectangle { 0, 0, child->get_width(), child->get_height() };
    if (overlap.width <= 0 or overlap.height <= 0) {
      continue;
    }
    auto hit = child->find_mouse_event_target(local);
    if (not hit.target) {
      continue;
    }
    hit.depth += 1;
    auto better = hit.depth != best.depth ? hit.depth > best.depth
        : hit.center != best.center    ? hit.center
                                       : hit.overlap > best.overlap;
    if (better) {
      best = std::move(hit);
    }
  }

  // The container itself is only the target when no deeper component took the
  // pointer: a widget under it must win over the panel behind it.
  if (best.depth == 0 and accept(this)) {
    auto overlap = cell & Rectangle { 0, 0, get_width(), get_height() };
    if (overlap.width > 0 and overlap.height > 0) {
      auto center = cell.contains(cell.x + cell.width / 2, cell.y + cell.height / 2);
      best = MouseHit { const_cast<Component*>(this)->shared_from_this(), 0, center, overlap.width * overlap.height };
    }
  }
  return best;
}

std::shared_ptr<Component> Component::get_mouse_event_target(Rectangle const &cell) const {
  return find_mouse_event_target(cell).target;
}

int Component::get_component_z_order(const std::shared_ptr<const Component> &c) const {
  if (c) {
    std::unique_lock lock(this->tree_mutex);
    if (c->get_parent().get() == this) {
      return get_component_index(c);
    }
  }
  return -1;
}

void Component::set_component_z_order(const std::shared_ptr<Component> &c, int new_z_order) {
  std::unique_lock lock(this->tree_mutex);
  int old_z_order = get_component_z_order(c);
  // Store parent because remove will clear it
  auto parent = c->get_parent();
  if (parent.get() == this and new_z_order == old_z_order) {
    return;
  }

  if (new_z_order > (int) this->components.size() or new_z_order < 0) {
    throw std::runtime_error("Illegal component position");
  }

  if (parent.get() == this) {
    if (new_z_order >= (int) this->components.size()) {
      throw std::runtime_error(std::format("Illegal component position {} should be less than {}", new_z_order, this->components.size()));
    }
  }

  assert_adding_none_cyclic(c);
  assert_adding_none_window(c);

//  if (get_containing_window() != component->get_containing_window()) {
//    throw std::runtime_error("Component and container should be in the same top-level window");
//  }

  parent->remove_delicately(c, shared_from_this(), new_z_order);
  add_delicately(c, parent, new_z_order);
}

void Component::add_delicately(const std::shared_ptr<Component> &c, const std::shared_ptr<Component> &parent, int z_order) {
  auto was_displayable = c->is_displayable(); // is_displayable() may change when parent changes

  if (parent.get() != this) {
    if (z_order == -1) {
      this->components.emplace_back(c);
    } else {
      this->components.emplace(std::next(this->components.begin(), z_order), c);
    }
    c->parent = shared_from_this();
  } else if (z_order < (int) this->components.size()) {
    this->components[z_order] = c;
  }

  invalidate_if_valid();

  if (is_displayable() and not was_displayable) {
    c->add_notify();
  }

  if (parent.get() != this) {
    if (this->layout) {
      layout->add_layout_component(c);
    }

    if (is_event_enabled(EventType::CONTAINER)) {
      fire_event<ContainerEvent>(shared_from_this(), ContainerEvent::COMPONENT_ADDED, c);
    }

    c->create_hierarchy_events(HierarchyEvent::PARENT_CHANGED, c, shared_from_this());

    // If component is focus owner or parent container of focus owner check that after reparenting
    // focus owner moved out if new container prohibit this kind of focus owner.
    if (c->is_focus_owner() and not c->can_be_focus_owner_recursively()) {
      c->transfer_focus();
    } else if (auto focus_owner = KeyboardFocusManager::single->get_focus_owner()) {
      if (focus_owner and is_parent_of(focus_owner) and not focus_owner->can_be_focus_owner_recursively()) {
        focus_owner->transfer_focus();
      }
    }
  } else {
    c->create_hierarchy_events(HierarchyEvent::PARENT_CHANGED, c, shared_from_this());
  }
}

bool Component::remove_delicately(const std::shared_ptr<Component> &c, const std::shared_ptr<Component> &new_parent, int new_z_order) {
  auto old_z_order = get_component_z_order(c);
  auto need_remove_notify = c->is_displayable() and not new_parent->is_displayable();
  if (need_remove_notify) {
    c->remove_notify();
  }

  if (new_parent.get() != this) {
    if (this->layout) {
      this->layout->remove_layout_component(c);
    }
    c->parent.reset();

    this->components.erase(std::next(this->components.begin(), old_z_order));

    invalidate_if_valid();
  } else {
    // We should remove component and then
    // add it at the new_z_order without new_z_order decrement if even we shift components to the left
    // after remove. Consult the rules below:
    // 2->4: 012345 -> 013425, 2->5: 012345 -> 013452
    // 4->2: 012345 -> 014235
    this->components.erase(std::next(this->components.begin(), old_z_order));
    this->components.emplace(std::next(this->components.begin(), new_z_order), c);
  }

  if (c->parent.expired()) { // was actually removed
    if (is_event_enabled(EventType::CONTAINER)) {
      fire_event<ContainerEvent>(shared_from_this(), ContainerEvent::COMPONENT_REMOVED, c);
    }

    c->create_hierarchy_events(HierarchyEvent::PARENT_CHANGED, c, shared_from_this());
  }

  return need_remove_notify;
}

bool Component::can_contain_focus_owner(const std::shared_ptr<Component> &candidate) {
  if (not (is_enabled() and is_displayable() and is_visible() and is_focusable())) {
    return false;
  }

  if (is_focus_cycle_root()) {
    if (auto policy = std::dynamic_pointer_cast<DefaultFocusTraversalPolicy>(get_focus_traversal_policy()); policy and not policy->accept(candidate)) {
      return false;
    }
  }

  std::unique_lock lock(this->tree_mutex);
  if (auto parent = get_parent()) {
    return parent->can_contain_focus_owner(candidate);
  }
  return true;

}

bool Component::can_be_focus_owner_recursively() {
  if (not can_be_focus_owner()) {
    return false;
  }

  std::unique_lock lock(this->tree_mutex);
  if (auto parent = get_parent()) {
    return parent->can_contain_focus_owner(shared_from_this());
  }

  return true;
}

std::shared_ptr<ActionMap> Component::get_action_map(bool create) const {
  if (not this->action_map and create) {
    this->action_map = std::make_shared<ActionMap>();
  }
  return this->action_map;
}

std::shared_ptr<InputMap> Component::get_input_map(InputCondition condition, bool create) const {
  switch (condition) {
  case WHEN_FOCUSED:
    if (not this->focus_input_map and create) {
      this->focus_input_map = std::make_shared<InputMap>();
    }
    return this->focus_input_map;
  case WHEN_ANCESTOR_OF_FOCUSED_COMPONENT:
    if (not this->ancestor_input_map and create) {
      this->ancestor_input_map = std::make_shared<InputMap>();
    }
    return this->ancestor_input_map;
  case WHEN_IN_FOCUSED_WINDOW:
    if (not this->window_input_map and create) {
      this->window_input_map = std::make_shared<ComponentInputMap>(const_cast<Component*>(this));
    }
    return this->window_input_map;
  }
  return {};
}

void Component::set_input_map(InputCondition condition, const std::shared_ptr<InputMap> &map) {
  switch (condition) {
  case WHEN_IN_FOCUSED_WINDOW:
    if (auto component_input_map = std::dynamic_pointer_cast<ComponentInputMap>(map)) {
      this->window_input_map = component_input_map;
    } else {
      throw std::runtime_error("WHEN_IN_FOCUSED_WINDOW InputMaps must be of type ComponentInputMap");
    }
    register_with_keyboard_manager(false);
    break;
  case WHEN_ANCESTOR_OF_FOCUSED_COMPONENT:
    this->ancestor_input_map = map;
    break;
  case WHEN_FOCUSED:
    this->focus_input_map = map;
    break;
  }
}

void Component::reset_keyboard_actions() {
  for (auto &&condition : { InputCondition::WHEN_FOCUSED, InputCondition::WHEN_ANCESTOR_OF_FOCUSED_COMPONENT, InputCondition::WHEN_IN_FOCUSED_WINDOW }) {
    if (auto input_map = get_input_map(condition, false)) {
      input_map->clear();
    }
  }

  if (this->action_map) {
    this->action_map->clear();
  }
}

std::shared_ptr<Component> Component::find_traversal_root() const {
  // I potentially have two roots, myself and my root parent
  // If I am the current root, then use me
  // If none of my parents are roots, then use me
  // If my root parent is the current root, then use my root parent
  // If neither I nor my root parent is the current root, then
  // use my root parent (a guess)

  auto current_focus_cycle_root = KeyboardFocusManager::single->get_current_focus_cycle_root();
  auto root = std::shared_ptr<Component> { };

  if (current_focus_cycle_root.get() == this) {
    root = current_focus_cycle_root;
  } else {
    root = get_focus_cycle_root_ancestor();
    if (not root) {
      root = const_cast<Component*>(this)->shared_from_this();
    }
  }

  if (root != current_focus_cycle_root) {
    KeyboardFocusManager::single->set_current_focus_cycle_root(root);
  }
  return root;
}

void Component::revalidate() {
  if (this->parent.expired()) {
    // Without a parent there is no tree to keep valid, so nothing to defer.
    // The component validates when it is added to a displayed hierarchy.
    return;
  }
  if (screen.is_event_dispatching_thread()) {
    invalidate();
    // The window re-validates its tree at its next paint, so make sure a
    // validation pass is actually scheduled (it is a cheap no-op when the
    // layout does not change anything; layout changes repaint by themselves).
    if (auto window = get_containing_window()) {
      screen.post([window] {
        window->validate();
      });
    }
  } else {
    // Not on the event dispatch thread: the caller must marshal to it;
    // validation only ever runs on the dispatch thread.
  }
}

void Component::set_tool_tip_text(std::string const &tool_tip_text) {
  this->tool_tip_text = tool_tip_text;
  if (not this->tool_tip_text.value().empty()) {
    ToolTipManager::register_component(shared_from_this());
  } else {
    ToolTipManager::unregister_component(shared_from_this());
  }
}

void Component::set_ui(std::shared_ptr<laf::ComponentUI> const &ui) {
  if (this->ui) {
    this->ui->uninstall_ui(shared_from_this());
  }
  this->ui = ui;
  if (this->ui) {
    this->ui->install_ui(shared_from_this());
  }
  revalidate();
  repaint();
}

void Component::set_focusable(bool value) {
  this->flags.is_focus_traversable_overridden = true;
  if (this->focusable != value) {
    this->focusable = value;

    if (this->focusable and is_focus_owner() and KeyboardFocusManager::single->is_auto_focus_transfer_enabled()) {
      transfer_focus(true);
    }
    KeyboardFocusManager::single->clear_most_recent_focus_owner(shared_from_this());
  }
}

Point Component::get_location_on_screen() const {
  auto lock = get_tree_lock();
  if (not is_showing()) {
    throw std::runtime_error("component must be showing on the screen to determine its location");
  }
  auto p = get_location();
  auto root = const_cast<Component *>(this);
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    p.x += parent->get_x();
    p.y += parent->get_y();
    root = parent.get();
  }
  if (auto origin = root->get_display_origin()) {
    p.x += origin->x;
    p.y += origin->y;
  }
  return p;
}

void Component::register_with_keyboard_manager(bool only_if_new) {
  auto strokes = std::vector<KeyStroke> { };
  auto registered = get_client_property<std::shared_ptr<std::unordered_set<KeyStroke>>>(WHEN_IN_FOCUSED_WINDOW_BINDINGS_KEY);
  if (auto input_map = get_input_map(InputCondition::WHEN_IN_FOCUSED_WINDOW, false)) {
    // Push any new KeyStrokes to the KeyboardManager.
    strokes = input_map->get_all_keys();
    if (not strokes.empty()) {
      for (auto i = int(strokes.size() - 1); i >= 0; --i) {
        if (not only_if_new or not registered or not registered->contains(strokes[i])) {
          register_with_keyboard_manager(strokes[i]);
        }

        if (registered) {
          registered->erase(strokes[i]);
        }
      }
    }
  }

  // Remove any old ones.
  if (registered and not registered->empty()) {
    for (auto it = registered->begin(); it != registered->end(); ++it) {
      unregister_with_keyboard_manager(*it);
    }
    registered->clear();
  }

  // Updated the registered.
  if (not strokes.empty()) {
    if (not registered) {
      registered = set_client_property(WHEN_IN_FOCUSED_WINDOW_BINDINGS_KEY, std::make_shared<std::unordered_set<KeyStroke>>(strokes.size()));
    }
    for (auto &&stroke : strokes) {
      registered->emplace(stroke);
    }
  }
}

void Component::unregister_with_keyboard_manager() {
  if (auto registered = get_client_property<std::shared_ptr<std::unordered_set<KeyStroke>>>(WHEN_IN_FOCUSED_WINDOW_BINDINGS_KEY)) {
    for (auto &&stroke : *registered) {
      unregister_with_keyboard_manager(stroke);
    }
    registered->clear();
  }
}

void Component::register_with_keyboard_manager(KeyStroke const &key_stroke) const {
  KeyboardManager::single->register_key_stroke(key_stroke, const_cast<Component*>(this)->shared_from_this());
}

void Component::unregister_with_keyboard_manager(KeyStroke const &key_stroke) const {
  KeyboardManager::single->unregister_key_stroke(key_stroke, const_cast<Component*>(this)->shared_from_this());
}

void Component::paint_immediately(Rectangle const &rect) const {
  if (is_showing()) {
    if (auto painting_origin = get_painting_origin()) {
      painting_origin->paint_immediately( { convert_point(rect.location(), const_cast<Component*>(this)->shared_from_this(), painting_origin), rect.size() });
    } else {
      auto self = const_cast<Component*>(this)->shared_from_this();
      auto translucent = false;
      for (auto p = self; p; p = p->get_parent()) {
        if (p->get_opacity() < 1.0) {
          translucent = true;
          break;
        }
      }
      if (translucent) {
        // A translucent component must be composited over the backdrop under
        // it; refreshing paints every window in stack order, so each opacity
        // group sees the content beneath it rather than its own last frame.
        screen.refresh();
        return;
      }
      auto x = rect.x, y = rect.y;
      auto c = self;
      while (not c->is_opaque()) {
        if (auto parent = c->get_parent()) {
          x += c->get_x();
          y += c->get_y();
          c = parent;
        } else {
          break;
        }
      }

      c->paint_immediately_impl( { x, y, rect.width, rect.height });
    }
  }
}

void Component::paint_immediately_impl(Rectangle const &bounds) const {
  auto clip = bounds;
  auto on_top = always_on_top() and is_opaque();
  if (on_top) {
    clip &= get_bounds();
    if (clip.empty()) {
      return;
    }
  }

  auto offset_x = 0, offset_y = 0;
  auto path_index = -1;

  auto path = std::vector<std::shared_ptr<Component>> { };
  path.reserve(10);

  auto c = const_cast<Component*>(this)->shared_from_this(), painting_component = c;
  for (auto child = std::shared_ptr<Component> { }; c and not is_window(c); child = c, c = c->get_parent()) {
    path.emplace_back(c);

    if (not on_top and not c->is_optimized_painting_enabled()) {
      auto reset_painting_component = false;
      // Children of c may overlap, three possible cases for the
      // painting region:
      // . Completely obscured by an opaque sibling, in which
      //   case there is no need to paint.
      // . Partially obscured by a sibling: need to start
      //   painting from c.
      // . Otherwise we aren't obscured and thus don't need to
      //   start painting from parent.
      if (c.get() != this) {
        if (c->is_painting_origin()) {
          reset_painting_component = true;
        } else {
          auto i = 0U;
          for (; i < c->components.size(); ++i) {
            if (c->components[i] == child) {
              break;
            }

            switch (c->get_obscured_state(i, clip)) {
            case ObscuredState::NOT_OBSCURED:
              reset_painting_component = false;
              break;
            case ObscuredState::COMPLETELY_OBSCURED:
              return;
            default:
              reset_painting_component = true;
              break;
            }

          }
        }
      }

      if (reset_painting_component) {
        painting_component = c;
        path_index = path.size();
        offset_x = offset_y = 0;
      }
    }

    // if we aren't on top, include the parent's clip
    if (not on_top) {
      clip &= Rectangle { 0, 0, c->get_width(), c->get_height() };
      clip.x += c->get_x();
      clip.y += c->get_y();
      offset_x += c->get_x();
      offset_y += c->get_y();
    }
  }

  if (not c or not c->is_displayable() or clip.empty()) {
    return;
  }

  painting_component->flags.is_repainting = true;

  clip.x -= offset_x;
  clip.y -= offset_y;

  // Notify the Components that are going to be painted of the
  // child component to paint to.
  if (painting_component.get() != this) {
    for (auto i = path_index; i > 0; i--) {
      path[i]->painting_child = path[i - 1].get();
    }
  }

  try {
    if (auto g = c->get_graphics()) {
      painting_component->paint(*g);
    }
  } catch (...) {
  }

  if (painting_component.get() != this) {
    for (auto i = path_index; i > 0; i--) {
      path[i]->painting_child = nullptr;
    }
  }

  painting_component->flags.is_repainting = false;
}

bool Component::is_painting_origin() const {
  return false;
}

std::shared_ptr<Component> Component::get_painting_origin() const {
  for (auto p = const_cast<Component*>(this)->shared_from_this(); p; p = p->get_parent()) {
    if (p->is_painting_origin()) {
      return p;
    }
  }
  return {};
}

Component::ObscuredState Component::get_obscured_state(int component_index, Rectangle const &bounds) const {
  auto result = ObscuredState::NOT_OBSCURED;
  for (int i = component_index - 1; i >= 0; i--) {
    auto sibling = get_component(i);
    if (not sibling->is_visible()) {
      continue;
    }

    auto opaque = sibling->is_fully_opaque();
    if (not opaque) {
      if (result == ObscuredState::PARTIALLY_OBSCURED) {
        continue;
      }
    }

    auto sibling_bounds = sibling->get_bounds();
    if (opaque and bounds.left() >= sibling_bounds.left() and //
        bounds.right() <= sibling_bounds.right() and //
        bounds.top() >= sibling_bounds.top() and //
        bounds.bottom() <= sibling_bounds.bottom()) {
      return ObscuredState::COMPLETELY_OBSCURED;
    } else if (result == ObscuredState::NOT_OBSCURED and //
        not ((bounds.right() <= sibling_bounds.left()) or //
            (bounds.bottom() <= sibling_bounds.top()) or //
            (bounds.left() >= sibling_bounds.right()) or //
            (bounds.top() >= sibling_bounds.bottom()))) {
      result = ObscuredState::PARTIALLY_OBSCURED;
    }
  }
  return result;
}

std::unique_ptr<Graphics> Component::get_graphics() const {
  if (auto parent = get_parent()) {
    auto g = parent->get_graphics();
    g->translate(get_x(), get_y());
    g->set_clip_rect(0, 0, get_width(), get_height());
    return g;
  } else {
    return screen.get_graphics(get_bounds());
  }
}

Dimension Component::get_preferred_size() const {
  if (this->preferred_size.has_value()) {
    // An explicitly requested size is stable: it survives validation and is
    // never recomputed from the layout.
    return this->preferred_size.value();
  } else if (this->ui) {
    if (auto size = this->ui->get_preferred_size(shared_from_this())) {
      return size.value();
    }
  }

  // The layout-computed size is cached only while the component is valid:
  // invalidate() clears preferred_cache, so a change in the children (their
  // sizes, visibility, text) is reflected by the next call. Caching into the
  // preferred_size property instead would freeze the size forever -- the
  // stale-size bug that kept a re-shown layout at the size it had while its
  // child was still hidden.
  if (this->flags.is_valid and this->preferred_cache.has_value()) {
    return this->preferred_cache.value();
  }

  auto lock = get_tree_lock();
  if (this->layout) {
    this->preferred_cache = this->layout->get_preferred_layout_size(shared_from_this());
  } else if (this->minimum_size.has_value()) {
    this->preferred_cache = this->minimum_size.value();
  } else {
    this->preferred_cache = this->minimum_cache;
  }
  return this->preferred_cache.value_or(Dimension { });
}

void Component::set_preferred_size(std::optional<Dimension> preferred_size) {
  this->preferred_size = std::move(preferred_size);
  // Setting (or clearing) the explicit size invalidates the computed cache:
  // clearing it must fall back to a fresh layout computation, not to the
  // last computed size.
  this->preferred_cache.reset();
}

Dimension Component::get_minimum_size() const {
  if (this->minimum_size.has_value()) {
    return this->minimum_size.value();
  } else if (this->ui) {
    if (auto size = this->ui->get_minimum_size(shared_from_this())) {
      return size.value();
    }
  }

  if (not this->flags.is_valid or not this->minimum_cache.has_value()) {
    auto lock = get_tree_lock();
    if (this->layout) {
      this->minimum_cache = this->layout->get_minimum_layout_size(shared_from_this());
    } else {
      this->minimum_cache = this->size;
    }
  }
  return this->minimum_cache.value_or(Dimension { });
}

void Component::set_minimum_size(std::optional<Dimension> minimum_size) {
  this->minimum_size = std::move(minimum_size);
  // Setting (or clearing) the explicit size drops the computed caches, so a
  // cleared minimum is recomputed from the layout and a leaf's preferred size
  // (which falls back to its minimum) follows the new value.
  this->minimum_cache.reset();
  this->preferred_cache.reset();
}

Dimension Component::get_maximum_size() const {
  if (this->maximum_size.has_value()) {
    return this->maximum_size.value();
  } else if (this->ui) {
    if (auto size = this->ui->get_maximum_size(shared_from_this())) {
      return size.value();
    }
  }

  if (not this->flags.is_valid or not this->maximum_cache.has_value()) {
    auto lock = get_tree_lock();
    if (this->layout) {
      this->maximum_cache = this->layout->get_maximum_layout_size(shared_from_this());
    } else {
      this->maximum_cache = Dimension::max();
    }
  }

  return this->maximum_cache.value_or(Dimension { });
}

void Component::set_maximum_size(std::optional<Dimension> maximum_size) {
  this->maximum_size = std::move(maximum_size);
  this->maximum_cache.reset();
}

static float to_valid_alignment(float value) {
  return value > 1.0f ? 1.0f : value < 0.0f ? 0.0f : value;
}

float Component::get_alignment_x() const {
  if (not this->alignment_x.is_value_set()) {
    if (this->layout) {
      std::unique_lock lock(tree_mutex);
      return this->layout->get_layout_alignment_x(shared_from_this());
    }
  }
  return this->alignment_x;
}

void Component::set_alignment_x(float value) {
  this->alignment_x = to_valid_alignment(value);
}

float Component::get_alignment_y() {
  if (not this->alignment_y.is_value_set()) {
    if (this->layout) {
      std::unique_lock lock(tree_mutex);
      return this->layout->get_layout_alignment_y(shared_from_this());
    }
  }
  return this->alignment_y;
}

void Component::set_alignment_y(float value) {
  this->alignment_y = to_valid_alignment(value);
}

void Component::set_bounds(int x, int y, int width, int height) {
  auto lock = get_tree_lock();
  auto moved = (this->location.x != x) or (this->location.y != y);
  auto resized = (this->size.width != width) or (this->size.height != height);
  if (not resized and not moved) {
    return;
  }

  auto old_x = this->location.x;
  auto old_y = this->location.y;
  auto old_width = this->size.width;
  auto old_height = this->size.height;

  this->location.x = x;
  this->location.y = y;
  this->size.width = width;
  this->size.height = height;

  if (resized) {
    invalidate();
    log_resize_ln(to_string() << ": " << old_width << 'x' << old_height << " -> " << width << 'x' << height << " at (" << x << ", " << y << ")");
  }

  if (auto parent = this->parent.lock()) {
    parent->invalidate_if_valid();
  }

  if (moved or resized) {
    if (is_event_enabled(EventType::COMPONENT)) {
      if (resized) {
        screen.post<ComponentEvent>(shared_from_this(), ComponentEvent::COMPONENT_RESIZED);
      }
      if (moved) {
        screen.post<ComponentEvent>(shared_from_this(), ComponentEvent::COMPONENT_MOVED);
      }
    } else if (is_event_enabled(EventType::HIERARCHY_BOUNDS)) {
      if (resized) {
        create_child_hierarchy_bounds_events(HierarchyBoundsEvent::ANCESTOR_RESIZED);
      }
      if (moved) {
        create_child_hierarchy_bounds_events(HierarchyBoundsEvent::ANCESTOR_MOVED);
      }
    }
  }

  repaint_parent_if_needed(old_x, old_y, old_width, old_height);
}

}
