#include <tui++/SplitPane.h>

#include <tui++/Border.h>
#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>

#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SplitPaneUI.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace tui {

// Drags (and the release that ends them) are retargeted to the component that
// received the press, but a Component dispatches them only to screen
// listeners; see WindowMouseEventDispatcher. This observer is registered on
// the screen while the divider is dragged and translates nothing: the
// dispatcher already delivers drag coordinates in the pane's local space.
class SplitPaneDragObserver final: public EventListener<Event>, public std::enable_shared_from_this<SplitPaneDragObserver> {
  std::weak_ptr<SplitPane> pane;

public:
  explicit SplitPaneDragObserver(std::weak_ptr<SplitPane> const &pane) :
      pane(pane) {
  }

  void event_dispatched(Event &e) override {
    auto pane = this->pane.lock();
    if (not pane) {
      // The pane died while being dragged: stop observing.
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != pane) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &mouse = static_cast<MouseDragEvent &>(e);
      pane->drag_to(mouse.x, mouse.y);
      e.consume();
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      pane->end_drag();
      e.consume();
    }
  }
};

SplitPane::SplitPane() = default;

void SplitPane::init() {
  base::init();
  set_focusable(false);
  set_layout(std::make_shared<SplitPaneLayout>(*this));
  add_listener([this](MousePressEvent &e) {
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      if (on_press(e.x, e.y)) {
        e.consume();
      }
    } else {
      end_drag();
    }
  });
  // The window forwards drags to the press target only when the target
  // enables them; the screen observer above receives the rest.
  enable_events(EventType::MOUSE_DRAG);
}

std::shared_ptr<laf::ComponentUI> SplitPane::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void SplitPane::set_orientation(Orientation orientation) {
  if (this->orientation == orientation) {
    return;
  }
  this->orientation = orientation;
  this->last_extent = -1;
  revalidate();
  repaint();
}

void SplitPane::set_left_component(std::shared_ptr<Component> const &component) {
  if (this->left == component or (component and component == this->right)) {
    return;
  }
  if (this->left) {
    remove(this->left);
  }
  this->left = component;
  if (this->left) {
    add(this->left);
  }
  this->last_extent = -1;
  revalidate();
  repaint();
}

void SplitPane::set_right_component(std::shared_ptr<Component> const &component) {
  if (this->right == component or (component and component == this->left)) {
    return;
  }
  if (this->right) {
    remove(this->right);
  }
  this->right = component;
  if (this->right) {
    add(this->right);
  }
  this->last_extent = -1;
  revalidate();
  repaint();
}

void SplitPane::set_divider_location(int location) {
  location = snap_location(location);
  if (this->divider_location == location) {
    return;
  }
  this->divider_location = location;
  revalidate();
  repaint();
}

void SplitPane::set_resize_weight(double weight) {
  weight = std::clamp(weight, 0.0, 1.0);
  if (this->resize_weight == weight) {
    return;
  }
  this->resize_weight = weight;
}

void SplitPane::set_one_touch_expandable(bool expandable) {
  if (this->one_touch == expandable) {
    return;
  }
  this->one_touch = expandable;
  // The arrows need their own room on the divider, so its thickness changes
  // with the feature.
  this->last_extent = -1;
  revalidate();
  repaint();
}

int SplitPane::content_extent() const {
  auto insets = get_insets();
  return std::max(0, (this->orientation == Orientation::HORIZONTAL ? get_width() - insets.left - insets.right : get_height() - insets.top - insets.bottom));
}

int SplitPane::minimum_extent(Component const &component) const {
  auto minimum = component.get_minimum_size();
  return std::max(0, this->orientation == Orientation::HORIZONTAL ? minimum.width : minimum.height);
}

int SplitPane::snap_location(int location) const {
  auto cell = 1;
  if (auto metrics = screen.get_text_metrics()) {
    cell = std::max(1, this->orientation == Orientation::HORIZONTAL ? metrics->get_char_width('M') : metrics->get_line_height());
  }
  if (cell <= 1 or location <= 0) {
    return std::max(0, location);
  }
  return (location / cell) * cell;
}

Rectangle SplitPane::get_divider_bounds() const {
  if (not this->left or not this->right or not this->left->is_visible() or not this->right->is_visible()) {
    return { };
  }
  auto thickness = get_divider_width();
  if (thickness <= 0) {
    return { };
  }
  auto insets = get_insets();
  if (this->orientation == Orientation::HORIZONTAL) {
    auto x = this->left->get_x() + this->left->get_width();
    return { x, insets.top, thickness, std::max(0, get_height() - insets.top - insets.bottom) };

  }
  auto y = this->left->get_y() + this->left->get_height();
  return { insets.left, y, std::max(0, get_width() - insets.left - insets.right), thickness };
}

int SplitPane::get_divider_width() const {
  auto border = laf::LookAndFeel::get_border(this, "SplitPane.Divider");
  auto thickness = 0;
  if (border) {
    auto insets = border->get_border_insets(*this);
    thickness = this->orientation == Orientation::HORIZONTAL ? insets.left : insets.top;
  }
  // The band is a whole cell even when the theme's line is thinner: the mouse
  // reports cell centres, and a pixel-thin band could not be hit, let alone
  // dragged. The line stays the theme's thickness inside the band.
  auto cell = 1;
  if (auto metrics = screen.get_text_metrics()) {
    cell = std::max(1, this->orientation == Orientation::HORIZONTAL ? metrics->get_char_width('M') : metrics->get_line_height());
  }
  return std::max(0, std::max(thickness, cell));
}

Rectangle SplitPane::get_divider_hit_bounds() const {
  auto divider = get_divider_bounds();
  if (divider.empty()) {
    return { };
  }
  // The band is one cell thick, but the pane's origin can be a few pixels off
  // the terminal cell grid (the frame border). A reported cell then straddles
  // the band and a child; half a cell of margin on either side keeps both
  // adjacent cells inside the divider's target.
  auto cell = screen.get_mouse_cell_size();
  if (this->orientation == Orientation::HORIZONTAL) {
    auto margin = std::max(0, cell.width / 2);
    divider.x -= margin;
    divider.width += 2 * margin;
  } else {
    auto margin = std::max(0, cell.height / 2);
    divider.y -= margin;
    divider.height += 2 * margin;
  }
  return divider & Rectangle { 0, 0, get_width(), get_height() };
}

Component::MouseHit SplitPane::find_mouse_event_target(Rectangle const &cell) const {
  auto divider = get_divider_hit_bounds();
  if (not divider.empty() and divider.contains(cell.x + cell.width / 2, cell.y + cell.height / 2)) {
    auto overlap = cell & divider;
    return MouseHit { const_cast<SplitPane *>(this)->shared_from_this(), 0, true, overlap.width * overlap.height };
  }
  return Component::find_mouse_event_target(cell);
}

std::optional<SplitPane::OneTouch> SplitPane::get_one_touch() const {
  if (not this->one_touch or this->last_extent <= 0 or not this->left or not this->right or not this->left->is_visible() or not this->right->is_visible()) {
    return std::nullopt;
  }
  auto divider = get_divider_bounds();
  if (divider.empty()) {
    return std::nullopt;
  }
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return std::nullopt;
  }
  auto cell_width = metrics->get_char_width(Symbols::TRIANGLE_LEFT_POINTING_SMALL_BLACK.get_code());
  auto cell_height = metrics->get_line_height();

  // The collapse state follows the requested location, not the last laid-out
  // child widths: a second click before the next layout pass must still see
  // the collapse the first click asked for.
  auto available = std::max(0, content_extent() - get_divider_width());
  auto location = std::clamp(this->divider_location, 0, available);
  auto result = OneTouch { };
  result.leading_collapsed = location == 0;
  result.trailing_collapsed = available > 0 and location >= available;
  // The arrows sit on whole cells so a mouse report (which carries a cell
  // centre) lands inside one: the two buttons are centered on the divider,
  // floored to its cell grid.
  if (this->orientation == Orientation::HORIZONTAL) {
    if (divider.height < 2 * cell_height) {
      return std::nullopt;
    }
    auto rows = (divider.height - 2 * cell_height) / (2 * cell_height);
    auto top = divider.y + rows * cell_height;
    result.leading = { divider.x, top, divider.width, cell_height };
    result.trailing = { divider.x, top + cell_height, divider.width, cell_height };
  } else {
    if (divider.width < 2 * cell_width) {
      return std::nullopt;
    }
    auto columns = (divider.width - 2 * cell_width) / (2 * cell_width);
    auto left_x = divider.x + columns * cell_width;
    result.leading = { left_x, divider.y, cell_width, divider.height };
    result.trailing = { left_x + cell_width, divider.y, cell_width, divider.height };
  }
  return result;
}

void SplitPane::toggle_leading() {
  if (not this->left or not this->right) {
    return;
  }
  auto available = std::max(0, content_extent() - get_divider_width());
  auto location = std::clamp(this->divider_location, 0, available);
  if (location > 0) {
    this->leading_restore = location;
    set_divider_location(0);
    return;
  }
  auto restore = this->leading_restore;
  if (restore <= 0) {
    restore = std::max(1, content_extent() / 2);
  }
  set_divider_location(std::min(restore, available));
}

void SplitPane::toggle_trailing() {
  if (not this->left or not this->right) {
    return;
  }
  auto available = std::max(0, content_extent() - get_divider_width());
  auto location = std::clamp(this->divider_location, 0, available);
  if (available > 0 and location < available) {
    this->trailing_restore = location;
    set_divider_location(available);
    return;
  }
  auto restore = this->trailing_restore;
  if (restore <= 0) {
    restore = std::max(1, content_extent() / 2);
  }
  set_divider_location(std::min(restore, available));
}

bool SplitPane::on_press(int x, int y) {
  auto divider = get_divider_bounds();
  auto hit = get_divider_hit_bounds();
  if (auto touch = get_one_touch()) {
    if (touch->leading_collapsed or touch->trailing_collapsed) {
      // A collapsed side leaves the divider at its edge; the whole band
      // restores it, so the click does not have to find the one arrow.
      if (not hit.empty() and hit.contains(x, y)) {
        if (touch->leading_collapsed) {
          toggle_leading();
        } else {
          toggle_trailing();
        }
        return true;
      }
    } else if (touch->leading.contains(x, y)) {
      toggle_leading();
      return true;
    } else if (touch->trailing.contains(x, y)) {
      toggle_trailing();
      return true;
    }
  }
  if (hit.empty() or not hit.contains(x, y)) {
    return false;
  }
  auto horizontal = this->orientation == Orientation::HORIZONTAL;
  this->grab_offset = (horizontal ? x : y) - (horizontal ? divider.x : divider.y);
  this->dragging = true;
  register_drag_observer();
  return true;
}

void SplitPane::drag_to(int x, int y) {
  if (not this->dragging) {
    return;
  }
  auto location = (this->orientation == Orientation::HORIZONTAL ? x : y) - this->grab_offset;
  set_divider_location(location);
}

void SplitPane::end_drag() {
  if (not this->dragging) {
    return;
  }
  this->dragging = false;
  unregister_drag_observer();
}

void SplitPane::register_drag_observer() {
  if (not this->drag_observer) {
    this->drag_observer = std::make_shared<SplitPaneDragObserver>(std::static_pointer_cast<SplitPane>(shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void SplitPane::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void SplitPane::layout_split() {
  auto horizontal = this->orientation == Orientation::HORIZONTAL;
  auto insets = get_insets();
  auto x0 = insets.left;
  auto y0 = insets.top;
  auto width = std::max(0, get_width() - insets.left - insets.right);
  auto height = std::max(0, get_height() - insets.top - insets.bottom);

  auto leading = this->left and this->left->is_visible() ? this->left : nullptr;
  auto trailing = this->right and this->right->is_visible() ? this->right : nullptr;
  if (not leading or not trailing) {
    if (leading) {
      leading->set_bounds(x0, y0, width, height);
    } else if (trailing) {
      trailing->set_bounds(x0, y0, width, height);
    }
    this->last_extent = horizontal ? width : height;
    return;
  }

  auto divider = get_divider_width();
  auto extent = horizontal ? width : height;
  auto available = std::max(0, extent - divider);

  // A resize shares its delta through the weight, but a side the user
  // collapsed stays collapsed and keeps the divider at its edge.
  if (this->last_extent >= 0 and this->last_extent != extent) {
    auto last_available = std::max(0, this->last_extent - divider);
    if (this->divider_location <= 0) {
      this->divider_location = 0;
    } else if (this->divider_location >= last_available) {
      this->divider_location = available;
    } else {
      auto delta = extent - this->last_extent;
      this->divider_location += int(std::lround(delta * this->resize_weight));
      this->divider_location = snap_location(this->divider_location);
    }
  }
  this->last_extent = extent;

  auto location = std::clamp(this->divider_location, 0, available);
  if (location > 0 and location < available) {
    auto leading_minimum = std::min(available, minimum_extent(*leading));
    auto trailing_minimum = std::min(available - leading_minimum, minimum_extent(*trailing));
    location = std::clamp(location, leading_minimum, available - trailing_minimum);
  }

  if (horizontal) {
    leading->set_bounds(x0, y0, location, height);
    trailing->set_bounds(x0 + location + divider, y0, available - location, height);
  } else {
    leading->set_bounds(x0, y0, width, location);
    trailing->set_bounds(x0, y0 + location + divider, width, available - location);
  }
}

std::string SplitPane::to_string() const {
  return describe("split pane");
}

void SplitPaneLayout::layout(const std::shared_ptr<Component> &) {
  this->pane.layout_split();
}

std::optional<Dimension> SplitPaneLayout::get_preferred_layout_size(const std::shared_ptr<const Component> &target) {
  auto insets = target->get_insets();
  auto width = insets.left + insets.right;
  auto height = insets.top + insets.bottom;
  auto leading = this->pane.left and this->pane.left->is_visible() ? this->pane.left : nullptr;
  auto trailing = this->pane.right and this->pane.right->is_visible() ? this->pane.right : nullptr;
  if (not leading and not trailing) {
    return Dimension { std::max(1, width), std::max(1, height) };
  }
  if (not leading or not trailing) {
    auto const &only = leading ? leading : trailing;
    auto preferred = only->get_preferred_size();
    return Dimension { width + preferred.width, height + preferred.height };
  }
  auto a = leading->get_preferred_size();
  auto b = trailing->get_preferred_size();
  if (this->pane.orientation == Orientation::HORIZONTAL) {
    return Dimension { width + a.width + this->pane.get_divider_width() + b.width, height + std::max(a.height, b.height) };
  }
  return Dimension { width + std::max(a.width, b.width), height + a.height + this->pane.get_divider_width() + b.height };
}

std::optional<Dimension> SplitPaneLayout::get_minimum_layout_size(const std::shared_ptr<const Component> &target) {
  auto insets = target->get_insets();
  auto width = insets.left + insets.right;
  auto height = insets.top + insets.bottom;
  auto leading = this->pane.left and this->pane.left->is_visible() ? this->pane.left : nullptr;
  auto trailing = this->pane.right and this->pane.right->is_visible() ? this->pane.right : nullptr;
  if (not leading and not trailing) {
    return Dimension { std::max(1, width), std::max(1, height) };
  }
  if (not leading or not trailing) {
    auto const &only = leading ? leading : trailing;
    auto minimum = only->get_minimum_size();
    return Dimension { width + minimum.width, height + minimum.height };
  }
  auto a = leading->get_minimum_size();
  auto b = trailing->get_minimum_size();
  if (this->pane.orientation == Orientation::HORIZONTAL) {
    return Dimension { width + a.width + this->pane.get_divider_width() + b.width, height + std::max(a.height, b.height) };
  }
  return Dimension { width + std::max(a.width, b.width), height + a.height + this->pane.get_divider_width() + b.height };
}

}
