#include <tui++/lookandfeel/SplitPaneUI.h>

#include <tui++/Border.h>
#include <tui++/FocusTraversalPolicy.h>
#include <tui++/Graphics.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/Insets.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/SplitPane.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>

#include <tui++/border/LineBorder.h>
#include <tui++/border/TitledBorder.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

namespace {

void draw_arrow(Graphics &g, Rectangle const &bounds, Char const &glyph) {
  auto metrics = screen.get_text_metrics();
  auto width = metrics->get_char_width(glyph.get_code());
  auto height = metrics->get_line_height();
  // The plate is the glyph's cell centered on the arrow bounds: both arrows
  // share the same bounds, so the two plates stack without a horizontal shift.
  auto plate = Rectangle { bounds.x + (bounds.width - width) / 2, bounds.y + (bounds.height - height) / 2, width, height };
  auto background = g.get_background_color();
  g.fill_rect(plate);
  // Center the ink box inside the plate: the left and right triangles carry
  // different bearings in the raster font, so placing the pen at the plate
  // origin leaves them off the same vertical line. The plate's fill must stay
  // where it is, so the glyph is drawn without a background cell.
  auto box = metrics->get_glyph_bounds(glyph.get_code());
  g.set_background_color(std::nullopt);
  g.draw_char(glyph, plate.x + (width - box.width) / 2 - box.x, plate.y + (height - box.height) / 2 - box.y);
  g.set_background_color(background);
}

}

// Drags (and the release that ends them) are retargeted to the component that
// received the press, but a Component dispatches them only to screen
// listeners; see WindowMouseEventDispatcher. Registered while the divider is
// dragged; the dispatcher already delivers drag coordinates in the pane's
// local space.
class SplitPaneUI::DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
  std::weak_ptr<SplitPane> pane;

public:
  explicit DragObserver(std::weak_ptr<SplitPane> const &pane) :
      pane(pane) {
  }

  void event_dispatched(Event &e) override {
    auto pane = this->pane.lock();
    if (not pane) {
      // The split died while being dragged: stop observing.
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != pane) {
      return;
    }
    auto ui = pane->get_ui();
    if (not ui) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &mouse = static_cast<MouseDragEvent &>(e);
      ui->drag_to(mouse.x, mouse.y);
      e.consume();
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      ui->end_drag();
      e.consume();
    }
  }
};

// Watches presses that reach a child of the split (a pane content that accepts
// mouse events, such as a panel with a context menu): the split itself only
// receives presses no child took, so a screen observer is what sees every one.
class SplitPaneUI::FocusObserver final: public EventListener<Event>, public std::enable_shared_from_this<FocusObserver> {
  std::weak_ptr<SplitPane> split;

public:
  explicit FocusObserver(std::weak_ptr<SplitPane> const &split) :
      split(split) {
  }

  void event_dispatched(Event &e) override {
    auto split = this->split.lock();
    if (not split) {
      screen.remove_listener(shared_from_this());
      return;
    }
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    auto source = std::dynamic_pointer_cast<Component>(e.source);
    if (not source or source.get() == split.get()) {
      return;
    }
    if (auto ui = split->get_ui()) {
      ui->pane_pressed(source);
    }
  }
};

SplitPaneUI::~SplitPaneUI() {
  if (this->focus_listening) {
    KeyboardFocusManager::single->remove_property_change_listener("focusOwner", this->focus_listener);
  }
}

void SplitPaneUI::install_ui(std::shared_ptr<Component> const &c) {
  this->split_pane = static_cast<SplitPane*>(c.get());
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "SplitPane.BackgroundColor", "SplitPane.ForegroundColor");

  this->focus_listener = forward_to_ui<SplitPaneUI>(std::weak_ptr<Component> { c }, &SplitPaneUI::focus_changed);
  KeyboardFocusManager::single->add_property_change_listener("focusOwner", this->focus_listener);
  this->focus_listening = true;

  install_pane_borders();
  install_listeners();
}

void SplitPaneUI::uninstall_ui(std::shared_ptr<Component> const &) {
  uninstall_listeners();
  if (this->focus_listening) {
    KeyboardFocusManager::single->remove_property_change_listener("focusOwner", this->focus_listener);
    this->focus_listening = false;
  }
  this->split_pane = nullptr;
}

void SplitPaneUI::install_pane_borders() {
  if (not this->split_pane) {
    return;
  }
  auto install = [this](std::shared_ptr<Panel> const &pane) {
    if (auto border = pane->get_border(); border and not is_theme_resource(border)) {
      return;
    }
    auto line = std::dynamic_pointer_cast<LineBorder>(LookAndFeel::get_border(this->split_pane, "SplitPane.Pane.Border"));
    if (not line) {
      auto color = LookAndFeel::get<std::optional<Color>>(this->split_pane, "SplitPane.ForegroundColor");
      if (not color) {
        color = this->split_pane->get_foreground_color();
      }
      line = std::make_shared<LineBorder>(Stroke::LIGHT, color);
    }
    auto alignment = parse_horizontal_alignment(LookAndFeel::get<std::string>(this->split_pane, "SplitPane.Pane.TitleAlignment", "LEFT"));
    auto border = LookAndFeel::make_theme_resource<TitledBorder>(
        std::move(line),
        LookAndFeel::get<std::optional<Color>>(this->split_pane, "SplitPane.Pane.FocusedColor"),
        std::string { },
        LookAndFeel::get<std::optional<Color>>(this->split_pane, "SplitPane.Pane.TitleForegroundColor"),
        LookAndFeel::get<std::optional<Color>>(this->split_pane, "SplitPane.Pane.FocusedTitleForegroundColor"),
        LookAndFeel::get<std::optional<Color>>(this->split_pane, "SplitPane.Pane.TitleBackgroundColor"),
        LookAndFeel::get<std::optional<Color>>(this->split_pane, "SplitPane.Pane.FocusedTitleBackgroundColor"),
        alignment);
    pane->set_border(border);
    pane->invalidate();
    pane->revalidate();
    pane->repaint();
  };

  install(this->split_pane->left_pane);
  install(this->split_pane->right_pane);
  this->split_pane->invalidate();
}

void SplitPaneUI::install_listeners() {
  auto weak_component = this->split_pane->weak_from_this();
  this->mouse_pressed_listener = forward_to_ui<SplitPaneUI>(weak_component, &SplitPaneUI::mouse_pressed);
  this->mouse_released_listener = forward_to_ui<SplitPaneUI>(weak_component, &SplitPaneUI::mouse_released);
  this->split_pane->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->split_pane->add_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
  this->focus_observer = std::make_shared<FocusObserver>(std::weak_ptr<SplitPane> { std::static_pointer_cast<SplitPane>(this->split_pane->shared_from_this()) });
  screen.add_listener(EventType::MOUSE_PRESS, this->focus_observer);
}

void SplitPaneUI::uninstall_listeners() {
  if (this->split_pane) {
    this->split_pane->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
    this->split_pane->remove_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
  }
  if (this->focus_observer) {
    screen.remove_listener(this->focus_observer);
    this->focus_observer.reset();
  }
  unregister_drag_observer();
  this->dragging = false;
}

void SplitPaneUI::focus_changed(PropertyChangeEvent &) {
  this->repaint_pane_frames();
}

void SplitPaneUI::mouse_pressed(MousePressEvent &e) {
  if (not this->split_pane) {
    return;
  }
  if (on_press(e.x, e.y)) {
    e.consume();
  } else {
    focus_pane_at(e.x, e.y);
  }
}

void SplitPaneUI::mouse_released(MousePressEvent &) {
  end_drag();
}

bool SplitPaneUI::on_press(int x, int y) {
  auto &pane = *this->split_pane;
  if (not pane.can_drag()) {
    return false;
  }
  auto divider = pane.get_divider_bounds();
  auto hit = pane.get_divider_hit_bounds();
  if (auto touch = pane.get_one_touch()) {
    auto leading_hit = touch->leading.contains(x, y);
    auto trailing_hit = touch->trailing.contains(x, y);
    if (touch->leading_collapsed) {
      // A collapsed side leaves the divider at its edge; the whole band and
      // the arrow on its border restore it.
      if (leading_hit or (not hit.empty() and hit.contains(x, y))) {
        pane.toggle_leading();
        return true;
      }
    } else if (touch->trailing_collapsed) {
      if (trailing_hit or (not hit.empty() and hit.contains(x, y))) {
        pane.toggle_trailing();
        return true;
      }
    } else if (leading_hit) {
      pane.toggle_leading();
      return true;
    } else if (trailing_hit) {
      pane.toggle_trailing();
      return true;
    }
  }
  if (hit.empty() or not hit.contains(x, y)) {
    return false;
  }
  auto horizontal = pane.orientation == Orientation::HORIZONTAL;
  auto seam = 0;
  if (divider.empty()) {
    if (not pane.left_pane->is_visible()) {
      return false;
    }
    seam = horizontal ? pane.left_pane->get_x() + pane.left_pane->get_width() : pane.left_pane->get_y() + pane.left_pane->get_height();
  } else {
    seam = horizontal ? divider.x : divider.y;
  }
  this->grab_offset = (horizontal ? x : y) - seam;
  this->dragging = true;
  register_drag_observer();
  return true;
}

void SplitPaneUI::drag_to(int x, int y) {
  if (not this->dragging or not this->split_pane) {
    return;
  }
  auto location = (this->split_pane->orientation == Orientation::HORIZONTAL ? x : y) - this->grab_offset;
  this->split_pane->set_divider_location(location);
}

void SplitPaneUI::end_drag() {
  if (not this->dragging) {
    return;
  }
  this->dragging = false;
  unregister_drag_observer();
}

void SplitPaneUI::register_drag_observer() {
  if (not this->drag_observer) {
    this->drag_observer = std::make_shared<DragObserver>(std::weak_ptr<SplitPane> { std::static_pointer_cast<SplitPane>(this->split_pane->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void SplitPaneUI::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void SplitPaneUI::focus_pane_at(int x, int y) {
  auto pane = std::shared_ptr<Panel> { };
  if (this->split_pane->left_pane->is_visible() and this->split_pane->left_pane->get_bounds().contains(x, y)) {
    pane = this->split_pane->left_pane;
  } else if (this->split_pane->right_pane->is_visible() and this->split_pane->right_pane->get_bounds().contains(x, y)) {
    pane = this->split_pane->right_pane;
  }
  if (pane) {
    focus_pane(pane, nullptr);
  }
}

void SplitPaneUI::focus_pane(std::shared_ptr<Panel> const &pane, std::shared_ptr<Component> const &clicked) {
  if (not pane->is_visible() or pane->contains_focus()) {
    return;
  }
  auto root = pane->get_focus_cycle_root_ancestor();
  auto policy = root ? root->get_focus_traversal_policy() : KeyboardFocusManager::single->get_default_focus_traversal_policy();
  if (not policy) {
    return;
  }
  // A click on a focus traversal stop (a button, field, list) lets that
  // component request its own focus; only a click on a non-stop descendant
  // (the pane's breathing space, a plain panel) moves focus into the pane.
  if (clicked and policy->get_first_component(clicked) == clicked) {
    return;
  }
  if (auto target = policy->get_first_component(pane); target and not target->is_focus_owner()) {
    target->request_focus(FocusEvent::Cause::MOUSE_EVENT);
  }
}

void SplitPaneUI::pane_pressed(std::shared_ptr<Component> const &source) {
  if (not this->split_pane) {
    return;
  }
  auto pane = std::shared_ptr<Panel> { };
  for (auto c = source; c and c.get() != this->split_pane; c = c->get_parent()) {
    if (auto other = std::dynamic_pointer_cast<SplitPane>(c); other and other.get() != this->split_pane) {
      return;
    }
    if (c.get() == this->split_pane->left_pane.get()) {
      pane = this->split_pane->left_pane;
      break;
    }
    if (c.get() == this->split_pane->right_pane.get()) {
      pane = this->split_pane->right_pane;
      break;
    }
  }
  if (pane) {
    focus_pane(pane, source);
  }
}

void SplitPaneUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &pane = static_cast<SplitPane const &>(*c);
  auto background = pane.get_background_color().value_or(Color { 0, 0, 0 });
  auto foreground = pane.get_foreground_color().value_or(Color { WHITE_COLOR });
  g.set_background_color(background);
  g.set_foreground_color(foreground);
  g.fill_rect(0, 0, c->get_width(), c->get_height());

  auto divider = pane.get_divider_bounds();
  auto border = LookAndFeel::get_border(&pane, "SplitPane.Divider");
  auto const *line = dynamic_cast<LineBorder const *>(border.get());
  if (pane.is_divider_rendered() and not divider.empty() and line) {
    g.set_background_color(background);
    g.set_foreground_color(line->get_line_color());
    g.set_stroke(line->get_stroke());
    if (pane.get_orientation() == Orientation::HORIZONTAL) {
      g.draw_vline(divider.x + divider.width / 2, divider.y, divider.height);
    } else {
      g.draw_hline(divider.x, divider.y + divider.height / 2, divider.width);
    }
  }

  if (pane.is_divider_rendered()) {
    paint_one_touch(g, pane);
  }
}

void SplitPaneUI::paint_one_touch(Graphics &g, SplitPane const &pane) const {
  auto touch = pane.get_one_touch();
  if (not touch) {
    return;
  }
  // The split's face carries both a divider arrow and one drawn over a pane
  // border: the face is the plate that makes the small glyph stand out from
  // whatever line color the border has.
  g.set_background_color(pane.get_background_color());
  g.set_foreground_color(pane.get_foreground_color());
  if (pane.get_orientation() == Orientation::HORIZONTAL) {
    // A collapsed side keeps only its restore arrow; otherwise the leading
    // arrow collapses the left component and the trailing one the right.
    if (touch->leading_collapsed) {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK);
    } else if (touch->trailing_collapsed) {
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_LEFT_POINTING_SMALL_BLACK);
    } else {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_LEFT_POINTING_SMALL_BLACK);
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK);
    }
  } else {
    if (touch->leading_collapsed) {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK);
    } else if (touch->trailing_collapsed) {
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_UP_POINTING_SMALL_BLACK);
    } else {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_UP_POINTING_SMALL_BLACK);
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK);
    }
  }
}

void SplitPaneUI::repaint_pane_frames() {
  if (not this->split_pane) {
    return;
  }
  auto repaint = [this](std::shared_ptr<Panel> const &pane) {
    if (not pane or not pane->is_visible()) {
      return;
    }
    auto bounds = pane->get_bounds();
    if (bounds.width <= 0 or bounds.height <= 0) {
      return;
    }
    auto insets = pane->get_insets();
    if (insets == Insets { }) {
      return;
    }
    auto split = this->split_pane;
    split->repaint(bounds.x, bounds.y, bounds.width, insets.top);
    split->repaint(bounds.x, bounds.y + bounds.height - insets.bottom, bounds.width, insets.bottom);
    auto middle = bounds.height - insets.top - insets.bottom;
    if (middle > 0) {
      split->repaint(bounds.x, bounds.y + insets.top, insets.left, middle);
      split->repaint(bounds.x + bounds.width - insets.right, bounds.y + insets.top, insets.right, middle);
    }
  };
  repaint(this->split_pane->left_pane);
  repaint(this->split_pane->right_pane);
}

}
