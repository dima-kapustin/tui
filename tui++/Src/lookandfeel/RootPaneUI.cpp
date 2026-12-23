#include <tui++/lookandfeel/RootPaneUI.h>
#include <tui++/lookandfeel/LazyActionMap.h>

#include <tui++/Button.h>
#include <tui++/Graphics.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/ActionMap.h>
#include <tui++/InputMap.h>
#include <tui++/KeyStroke.h>
#include <tui++/RootPane.h>
#include <tui++/Screen.h>
#include <tui++/Spacing.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/Window.h>

#include <tui++/border/LineBorder.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <chrono>
#include <string_view>

namespace tui::laf {

// The theme keys of the root pane's keyboard resources. One pair of maps
// serves every root pane: the resources are the look-and-feel's, and what they
// act on is resolved per event (the source root pane's default button).
constexpr std::string_view ACTION_MAP_KEY = "RootPane.ActionMap";
constexpr std::string_view ANCESTOR_INPUT_MAP_KEY = "RootPane.AncestorInputMap";

// The command of the default button's click, the way the menu items name
// theirs.
constexpr std::string CLICK = "do_click";

namespace {

// The resize directions whose edges the pointer is on.
constexpr int WEST = 1;
constexpr int EAST = 2;
constexpr int NORTH = 4;
constexpr int SOUTH = 8;

// The default flash shifts the window's colors a third of the way to the
// flash color: enough to read as a pulse, not so much that the content is
// lost while lit.
constexpr double FLASH_OPACITY = 0.35;

struct PaintPair {
  Color background;
  Color foreground;
};

std::string symbol_text(Char const &symbol) {
  return std::string(std::string_view(symbol));
}

std::string bracketed(Char const &symbol) {
  return "[" + symbol_text(symbol) + "]";
}

// One theme colour, or nothing when the theme leaves the key unset.
std::optional<Color> color_key(RootPane const &root_pane, std::string const &key) {
  return LookAndFeel::get<std::optional<Color>>(&root_pane, key);
}

// The window's face: the root pane's colors, which inherit the window's
// ("Frame.BackgroundColor", "Dialog.BackgroundColor").
PaintPair face_pair(RootPane const &root_pane) {
  return {
      root_pane.get_background_color().value_or(Color { 0, 0, 0 }),
      root_pane.get_foreground_color().value_or(Color { 255, 255, 255 }) };
}

PaintPair title_pair(RootPane const &root_pane) {
  auto face = face_pair(root_pane);
  return {
      color_key(root_pane, "RootPane.Title.BackgroundColor").value_or(face.background),
      color_key(root_pane, "RootPane.Title.ForegroundColor").value_or(face.foreground) };
}

// The pair the controls and the grip default to: the border's own, so they
// read as part of the border row instead of as separately colored buttons. A
// theme without a line border keeps the window face's colors.
PaintPair border_pair(RootPane const &root_pane) {
  auto pair = face_pair(root_pane);
  if (auto border = std::dynamic_pointer_cast<LineBorder>(root_pane.get_border())) {
    pair.background = border->get_background_color().value_or(pair.background);
    pair.foreground = border->get_line_color().value_or(pair.foreground);
  }
  return pair;
}

// The pair one control draws with. Unset keys inherit the border pair; a
// pressed pair the theme leaves out is the normal pair swapped, so the press
// is visible without another key.
PaintPair control_pair(RootPane const &root_pane, PaintPair const &base, std::string_view prefix, bool pressed) {
  auto prefix_string = std::string(prefix);
  auto normal = PaintPair {
      color_key(root_pane, prefix_string + ".BackgroundColor").value_or(base.background),
      color_key(root_pane, prefix_string + ".ForegroundColor").value_or(base.foreground) };
  if (not pressed) {
    return normal;
  }
  return {
      color_key(root_pane, prefix_string + ".PressedBackgroundColor").value_or(normal.foreground),
      color_key(root_pane, prefix_string + ".PressedForegroundColor").value_or(normal.background) };
}

// A unit-less theme spacing resolved against the chrome font's cell, so the
// same theme text pads equally on the text and the pixel backend.
int spacing_key(RootPane const &root_pane, char const *key, int unit) {
  auto value = LookAndFeel::get<std::string>(&root_pane, key, "NARROW");
  return spacing_units(value, std::max(1, unit), Spacing::NARROW);
}


std::string glyph_key(RootPane const &root_pane, char const *key, std::string fallback) {
  return LookAndFeel::get<std::string>(&root_pane, key, std::move(fallback));
}

// The origin that keeps a `length`-long axis on a `screen_length`-long screen.
int clamp_start(int value, int length, int screen_length) {
  auto far = screen_length - length;
  return std::clamp(value, std::min(0, far), std::max(0, far));
}

void paint_control(Graphics &g, TextMetrics const &metrics, Rectangle const &box, std::string_view glyph, int padding, PaintPair const &colors) {
  if (box.empty() or glyph.empty()) {
    return;
  }
  g.set_background_color(colors.background);
  g.fill_rect(box);
  g.set_foreground_color(colors.foreground);
  g.draw_string(glyph, box.x + padding, box.y + (box.height - metrics.get_line_height()) / 2);
}

}

void RootPaneUI::install_ui(std::shared_ptr<Component> const &c) {
  this->root_pane = static_cast<RootPane*>(c.get());

  install_keyboard_actions();

  // The press listener starts the chrome's gestures. It also makes the root
  // pane the hit target for a press no child claims, which is exactly the
  // chrome's area: the title strip, the border rows and the controls. A root
  // pane with no decoration paints nothing and handles nothing.
  this->mouse_press_listener = forward_to_ui<RootPaneUI>(std::weak_ptr<Component> { c }, &RootPaneUI::mouse_pressed);
  c->add_listener(this->mouse_press_listener);
}

void RootPaneUI::mouse_pressed(MousePressEvent &e) {
  if (e.id == MousePressEvent::MOUSE_PRESSED) {
    on_mouse_press(e);
  } else {
    on_mouse_release(e);
  }
}

void RootPaneUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  stop_listening_for_drags();
  c->remove_listener(this->mouse_press_listener);
  this->root_pane = nullptr;
}

RootPaneUI::~RootPaneUI() {
  stop_listening_for_drags();
}

class RootPaneUI::DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
  std::weak_ptr<RootPane> root_pane;

public:
  explicit DragObserver(std::weak_ptr<RootPane> const &root_pane) :
      root_pane(root_pane) {
  }

  void event_dispatched(Event &e) override {
    auto root_pane = this->root_pane.lock();
    if (not root_pane) {
      // The component went away while the gesture was live; stop observing.
      screen.remove_listener(shared_from_this());
      return;
    }
    auto ui = root_pane->get_ui();
    if (not ui) {
      return;
    }

    auto source = std::dynamic_pointer_cast<Component>(e.source);
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      if (source != root_pane) {
        return;
      }
      ui->on_mouse_drag(static_cast<MouseDragEvent&>(e));
      e.consume();
    } else if (e.id == MousePressEvent::MOUSE_RELEASED and source != root_pane) {
      // The release was reported to another window (the pointer left this
      // one): the pane's own listener never runs, so end the gesture here.
      ui->cancel_drag();
    }
  }
};

void RootPaneUI::start_listening_for_drags() {
  if (this->drag_observer) {
    return;
  }

  // The delegate only hears the drags that reach its window. Capture the
  // pointer so they (and the release) still arrive after the pointer leaves
  // the window's bounds: dragging a title upward crosses the top edge before
  // the window has followed.
  if (auto window = this->root_pane->get_containing_window()) {
    screen.set_mouse_capture(window);
    this->captured_window = window;
  }

  this->drag_observer = std::make_shared<DragObserver>(std::weak_ptr<RootPane> { std::static_pointer_cast<RootPane>(this->root_pane->shared_from_this()) });
  screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
}

void RootPaneUI::stop_listening_for_drags() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }

  // Drop the capture this gesture took, never another window's.
  if (auto window = this->captured_window.lock(); window and screen.get_mouse_capture() == window) {
    screen.set_mouse_capture({ });
  }
  this->captured_window.reset();
}

void RootPaneUI::cancel_drag() {
  stop_listening_for_drags();
  if (this->root_pane and not this->pressed_box.empty()) {
    this->root_pane->repaint(this->pressed_box);
  }
  this->drag = Drag::NONE;
  this->pressed_control = Control::NONE;
  this->pressed_box = { };
}

void RootPaneUI::install_keyboard_actions() {
  auto action_map = LookAndFeel::get<std::shared_ptr<ActionMap>>(ACTION_MAP_KEY);
  if (not action_map) {
    action_map = LookAndFeel::make_theme_resource<LazyActionMap>(load_action_map);
    LookAndFeel::put(ACTION_MAP_KEY, action_map);
  }
  LookAndFeel::replace_action_map(this->root_pane, action_map);

  auto input_map = LookAndFeel::get<std::shared_ptr<InputMap>>(ANCESTOR_INPUT_MAP_KEY);
  if (not input_map) {
    input_map = LookAndFeel::make_theme_resource<InputMap>();
    input_map->emplace(KeyStroke(KeyEvent::VK_ENTER, InputEvent::NO_MODIFIERS), CLICK);
    LookAndFeel::put(ANCESTOR_INPUT_MAP_KEY, input_map);
  }
  // Enter is bound on the root pane's WHEN_ANCESTOR_OF_FOCUSED_COMPONENT map
  // rather than a window-wide one: the same set of components answers to it
  // (everything below this root pane that does not claim Enter itself) and
  // the stroke still cannot reach another window.
  LookAndFeel::replace_input_map(this->root_pane, Component::WHEN_ANCESTOR_OF_FOCUSED_COMPONENT, input_map);
}

void RootPaneUI::load_action_map(LazyActionMap &map) {
  // Enter clicks the window's default button when it has one and it is
  // enabled.
  map.emplace(CLICK, [](ActionEvent &e) {
    auto root_pane = std::static_pointer_cast<RootPane>(e.source);
    if (auto button = root_pane->get_default_button(); button and button->is_enabled()) {
      button->do_click(std::chrono::milliseconds::zero());
    }
  });
}

RootPaneUI::Chrome RootPaneUI::chrome(RootPane const &root_pane) const {
  Chrome c;
  c.border = root_pane.get_insets();
  auto content = root_pane.get_content_insets();
  c.strip = Rectangle {
      c.border.left,
      0,
      std::max(0, root_pane.get_width() - c.border.left - c.border.right),
      std::max(0, content.top) };

  auto window = root_pane.get_containing_window();
  auto metrics = root_pane.get_title_metrics();
  if (not window or not metrics or c.strip.empty()) {
    return c;
  }

  c.line_height = metrics->get_line_height();
  auto cell = std::max(1, metrics->get_char_width('M'));
  c.control_padding = spacing_key(root_pane, "RootPane.Control.Padding", cell);
  c.title_padding = spacing_key(root_pane, "RootPane.Title.Padding", cell);
  auto gap = spacing_key(root_pane, "RootPane.Control.Gap", cell);

  auto close_glyph = glyph_key(root_pane, "RootPane.Close.Glyph", bracketed(Symbols::MULTIPLICATION_SIGN));
  auto maximize_glyph = window->is_maximized()
      ? glyph_key(root_pane, "RootPane.Maximize.RestoreGlyph", bracketed(Symbols::ARROW_DOWN))
      : glyph_key(root_pane, "RootPane.Maximize.Glyph", bracketed(Symbols::ARROW_UP));
  if (maximize_glyph.empty()) {
    maximize_glyph = glyph_key(root_pane, "RootPane.Maximize.Glyph", bracketed(Symbols::ARROW_UP));
  }
  auto grip_glyph = glyph_key(root_pane, "RootPane.Grip.Glyph", symbol_text(Symbols::UP_AND_LEFT_LIGHT));

  // The controls are right-aligned, the close control last (the rightmost one)
  // and the maximize control before it. A box that does not fit the strip is
  // dropped; the close control has the first claim.
  auto right = c.strip.right() - gap;
  if (window->is_closable() and not close_glyph.empty()) {
    auto width = metrics->get_width(close_glyph) + 2 * c.control_padding;
    if (right - width >= c.strip.x) {
      c.close_glyph = close_glyph;
      c.close_box = Rectangle { right - width, 0, width, c.strip.height };
      right = c.close_box.x - gap;
    }
  }
  if (window->is_maximizable() and not maximize_glyph.empty()) {
    auto width = metrics->get_width(maximize_glyph) + 2 * c.control_padding;
    if (right - width >= c.strip.x) {
      c.maximize_glyph = maximize_glyph;
      c.maximize_box = Rectangle { right - width, 0, width, c.strip.height };
      right = c.maximize_box.x - gap;
    }
  }

  c.title_area = Rectangle {
      c.strip.x + c.title_padding,
      0,
      std::max(0, right - c.title_padding - (c.strip.x + c.title_padding)),
      c.strip.height };

  // The grip sits in the bottom-right corner and is not painted while the
  // window is maximized (it has nothing to grow), or when the window or the
  // theme turns it off. The glyph needs a full cell even on the pixel backend,
  // where the border is one to three pixels thick, so the box reaches inward
  // as far as the glyph does.
  if (window->is_resizable() and window->is_grip() and not window->is_maximized() and not grip_glyph.empty()) {
    auto width = std::max(c.border.right, metrics->get_width(grip_glyph));
    auto height = std::max(c.border.bottom, c.line_height);
    c.grip_glyph = grip_glyph;
    c.grip = Rectangle { root_pane.get_width() - width, root_pane.get_height() - height, width, height };
  }
  return c;
}

void RootPaneUI::paint_chrome(Graphics &g, RootPane const &root_pane) const {
  auto window = root_pane.get_containing_window();
  auto metrics = root_pane.get_title_metrics();
  if (not window or not metrics) {
    return;
  }

  auto c = chrome(root_pane);
  if (c.strip.empty()) {
    return;
  }

  auto title = title_pair(root_pane);
  auto border_colors = border_pair(root_pane);
  if (LookAndFeel::get<bool>(&root_pane, "RootPane.Title.Fill", false)) {
    g.set_background_color(title.background);
    g.fill_rect(c.strip);
  }

  auto title_text = metrics->elide(window->get_title(), c.title_area.width);
  if (not title_text.empty()) {
    auto title_width = metrics->get_width(title_text);
    auto title_x = c.title_area.x;
    switch (parse_horizontal_alignment(LookAndFeel::get<std::string>(&root_pane, "RootPane.Title.Alignment", "CENTER"), HorizontalAlignment::CENTER)) {
    case HorizontalAlignment::LEFT:
    case HorizontalAlignment::LEADING:
      break;
    case HorizontalAlignment::RIGHT:
    case HorizontalAlignment::TRAILING:
      title_x = c.title_area.right() - title_width;
      break;
    case HorizontalAlignment::CENTER:
      title_x = c.title_area.x + (c.title_area.width - title_width) / 2;
      break;
    }
    title_x = std::clamp(title_x, c.title_area.x, std::max(c.title_area.x, c.title_area.right() - title_width));

    // The title's own face is the padding around the text; it never paints
    // into a control or past the strip.
    auto plate_x = std::max(c.strip.x, title_x - c.title_padding);
    auto plate_right = std::min(c.strip.right(), title_x + title_width + c.title_padding);
    auto plate = Rectangle { plate_x, 0, std::max(0, plate_right - plate_x), c.strip.height };
    if (not plate.empty()) {
      g.set_background_color(title.background);
      g.fill_rect(plate);
    }

    auto old_clip = g.get_clip_rect();
    g.clip_rect(c.title_area);
    g.set_foreground_color(title.foreground);
    g.draw_string(title_text, title_x, (c.strip.height - c.line_height) / 2);
    g.set_clip_rect(old_clip);
  }

  paint_control(g, *metrics, c.close_box, c.close_glyph, c.control_padding,
      control_pair(root_pane, border_colors, "RootPane.Close", pressed_control == Control::CLOSE));
  paint_control(g, *metrics, c.maximize_box, c.maximize_glyph, c.control_padding,
      control_pair(root_pane, border_colors, "RootPane.Maximize", pressed_control == Control::MAXIMIZE));

  if (not c.grip.empty() and not c.grip_glyph.empty()) {
    if (auto background = color_key(root_pane, "RootPane.Grip.BackgroundColor")) {
      g.set_background_color(*background);
      g.fill_rect(c.grip);
    }
    auto foreground = color_key(root_pane, "RootPane.Grip.ForegroundColor").value_or(border_colors.foreground);
    // The glyph alone: the corner's face was painted by the border and content
    // passes, and the last control's background must not fill the grip cell.
    auto old_background = g.get_background_color();
    g.set_background_color(std::nullopt);
    g.set_foreground_color(foreground);
    auto old_clip = g.get_clip_rect();
    g.clip_rect(c.grip);
    g.draw_string(c.grip_glyph, c.grip.right() - metrics->get_width(c.grip_glyph), c.grip.bottom() - c.line_height);
    g.set_clip_rect(old_clip);
    g.set_background_color(old_background);
  }
}

void RootPaneUI::paint_flash(Graphics &g, RootPane const &root_pane) const {
  auto window = root_pane.get_containing_window();
  if (not window or not window->is_flashing()) {
    return;
  }
  // The window carries the theme scope (a Dialog block overrides the
  // Window.Flash* keys), so the lookup goes through it, not the root pane.
  auto color = LookAndFeel::get<std::optional<Color>>(window.get(), "Window.FlashColor");
  auto opacity = std::clamp(LookAndFeel::get<double>(window.get(), "Window.FlashOpacity", FLASH_OPACITY), 0.0, 1.0);
  if (color and opacity > 0) {
    g.blend_rect(0, 0, root_pane.get_width(), root_pane.get_height(), *color, opacity);
  }
}

int RootPaneUI::edges_at(RootPane const &root_pane, int x, int y) const {
  auto border = root_pane.get_insets();
  auto cell = screen.get_mouse_cell_size();
  // The border may be thinner than the terminal's report cell; half a cell is
  // still a comfortable edge target on the pixel backend.
  auto left = std::max(border.left, std::max(1, cell.width / 2));
  auto right = std::max(border.right, std::max(1, cell.width / 2));
  auto top = std::max(border.top, std::max(1, cell.height / 2));
  auto bottom = std::max(border.bottom, std::max(1, cell.height / 2));

  auto edges = 0;
  if (x < left) {
    edges |= WEST;
  }
  if (x >= root_pane.get_width() - right) {
    edges |= EAST;
  }
  if (y < top) {
    edges |= NORTH;
  }
  if (y >= root_pane.get_height() - bottom) {
    edges |= SOUTH;
  }
  return edges;
}

void RootPaneUI::on_mouse_press(MousePressEvent &e) {
  auto root_pane = this->root_pane;
  if (not root_pane or root_pane->get_window_decoration_style() == RootPane::NONE) {
    return;
  }
  auto window = root_pane->get_containing_window();
  if (not window or not window->is_showing() or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }

  auto c = chrome(*root_pane);
  if (c.strip.empty()) {
    return;
  }

  auto self = root_pane->shared_from_this();
  auto screen_point = e.screen_position ? *e.screen_position : convert_point_to_screen(e.x, e.y, self);

  this->drag = Drag::NONE;
  this->pressed_control = Control::NONE;
  this->pressed_box = { };
  // A stale gesture (its window was hidden before the release arrived) must
  // not keep its capture or screen listener alive for this one.
  stop_listening_for_drags();

  if (not c.close_box.empty() and c.close_box.contains(e.x, e.y)) {
    window->to_front();
    this->drag = Drag::CONTROL;
    this->pressed_control = Control::CLOSE;
    this->pressed_box = c.close_box;
    start_listening_for_drags();
    root_pane->repaint(this->pressed_box);
    e.consume();
    return;
  }
  if (not c.maximize_box.empty() and c.maximize_box.contains(e.x, e.y)) {
    window->to_front();
    this->drag = Drag::CONTROL;
    this->pressed_control = Control::MAXIMIZE;
    this->pressed_box = c.maximize_box;
    start_listening_for_drags();
    root_pane->repaint(this->pressed_box);
    e.consume();
    return;
  }

  if (c.strip.contains(e.x, e.y)) {
    // The title row moves the window; a window the program made immovable has
    // no gesture there (the row is not an edge to resize either).
    if (window->is_movable()) {
      window->to_front();
      this->drag = Drag::MOVE;
      this->drag_origin = screen_point;
      this->window_origin = window->get_location();
      this->window_size = window->get_size();
      start_listening_for_drags();
      e.consume();
    }
    return;
  }

  if (not window->is_maximized() and window->is_resizable()) {
    auto edges = edges_at(*root_pane, e.x, e.y);
    if (edges != 0) {
      window->to_front();
      this->drag = Drag::RESIZE;
      this->resize_edges = edges;
      this->drag_origin = screen_point;
      this->window_origin = window->get_location();
      this->window_size = window->get_size();
      this->minimum_size = window->get_minimum_size();
      this->maximum_size = window->get_maximum_size();
      start_listening_for_drags();
      e.consume();
    }
  }
}

void RootPaneUI::on_mouse_release(MousePressEvent &e) {
  auto root_pane = this->root_pane;
  if (not root_pane or this->drag == Drag::NONE) {
    return;
  }

  auto window = root_pane->get_containing_window();
  if (this->drag == Drag::CONTROL and window and this->pressed_control != Control::NONE) {
    auto c = chrome(*root_pane);
    auto box = this->pressed_control == Control::CLOSE ? c.close_box : c.maximize_box;
    if (box.contains(e.x, e.y)) {
      if (this->pressed_control == Control::CLOSE) {
        window->close();
      } else {
        window->set_maximized(not window->is_maximized());
      }
    }
  }

  if (not this->pressed_box.empty()) {
    root_pane->repaint(this->pressed_box);
  }
  this->drag = Drag::NONE;
  this->pressed_control = Control::NONE;
  this->pressed_box = { };
  stop_listening_for_drags();
  e.consume();
}

void RootPaneUI::on_mouse_drag(MouseDragEvent &e) {
  auto root_pane = this->root_pane;
  if (not root_pane or this->drag == Drag::NONE) {
    return;
  }
  auto window = root_pane->get_containing_window();
  if (not window) {
    return;
  }

  auto self = root_pane->shared_from_this();
  // The terminal's screen point is what the window follows; converting the
  // event's window-local x/y back would add any move already applied since
  // the terminal translated it, and a queued pair of drags would jump.
  auto point = e.screen_position ? *e.screen_position : convert_point_to_screen(e.x, e.y, self);

  if (this->drag == Drag::CONTROL) {
    // Only the control the press landed on shows the pressed face; dragging
    // off it cancels the action, the way a button does.
    auto c = chrome(*root_pane);
    auto box = this->pressed_control == Control::CLOSE ? c.close_box : c.maximize_box;
    if (this->pressed_control != Control::NONE and not box.contains(e.x, e.y)) {
      auto old = this->pressed_box;
      this->pressed_control = Control::NONE;
      this->pressed_box = { };
      root_pane->repaint(old);
    }
    e.consume();
    return;
  }

  if (this->drag == Drag::MOVE) {
    if (window->is_maximized()) {
      // Restoring a maximized window on the first drag keeps the pointer where
      // it grabbed the title: the restored width keeps the same proportional
      // grab column, the title row stays under the pointer.
      auto maximized_bounds = window->get_bounds();
      auto grab_x = this->drag_origin.x - maximized_bounds.x;
      auto grab_y = this->drag_origin.y - maximized_bounds.y;
      window->set_maximized(false);

      auto size = window->get_size();
      auto x = point.x - grab_x * size.width / std::max(1, maximized_bounds.width);
      auto y = point.y - grab_y;
      window->set_location(
          clamp_start(x, size.width, screen.get_width()),
          clamp_start(y, size.height, screen.get_height()));

      // The restore consumed the drag so far; the next event moves from here.
      this->drag_origin = point;
      this->window_origin = window->get_location();
      this->window_size = size;
      e.consume();
      return;
    }

    auto x = this->window_origin.x + point.x - this->drag_origin.x;
    auto y = this->window_origin.y + point.y - this->drag_origin.y;
    window->set_location(
        clamp_start(x, this->window_size.width, screen.get_width()),
        clamp_start(y, this->window_size.height, screen.get_height()));
    e.consume();
    return;
  }

  if (this->drag == Drag::RESIZE) {
    auto right = this->window_origin.x + this->window_size.width;
    auto bottom = this->window_origin.y + this->window_size.height;
    auto x = this->window_origin.x;
    auto y = this->window_origin.y;
    auto width = this->window_size.width;
    auto height = this->window_size.height;

    auto min_width = std::max(1, this->minimum_size.width);
    auto min_height = std::max(1, this->minimum_size.height);
    auto max_width = std::max(min_width, this->maximum_size.width);
    auto max_height = std::max(min_height, this->maximum_size.height);

    if (this->resize_edges & WEST) {
      auto lower = std::max(0, right - max_width);
      auto upper = std::max(lower, right - min_width);
      auto next_x = std::clamp(point.x, lower, upper);
      width = right - next_x;
      x = next_x;
    }
    if (this->resize_edges & EAST) {
      auto upper = std::max(min_width, std::min(max_width, screen.get_width() - x));
      width = std::clamp(point.x - x + 1, min_width, upper);
    }
    if (this->resize_edges & NORTH) {
      auto lower = std::max(0, bottom - max_height);
      auto upper = std::max(lower, bottom - min_height);
      auto next_y = std::clamp(point.y, lower, upper);
      height = bottom - next_y;
      y = next_y;
    }
    if (this->resize_edges & SOUTH) {
      auto upper = std::max(min_height, std::min(max_height, screen.get_height() - y));
      height = std::clamp(point.y - y + 1, min_height, upper);
    }

    window->set_bounds(x, y, width, height);
    e.consume();
  }
}

}
