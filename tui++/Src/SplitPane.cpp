#include <tui++/SplitPane.h>

#include <tui++/Border.h>
#include <tui++/BorderLayout.h>
#include <tui++/Insets.h>
#include <tui++/Panel.h>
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

std::shared_ptr<laf::SplitPaneUI> SplitPane::get_ui() const {
  auto ui = this->ui.value();
  return ui ? std::static_pointer_cast<laf::SplitPaneUI>(ui) : nullptr;
}

void SplitPane::set_orientation(Orientation orientation) {
  if (this->orientation == orientation) {
    return;
  }
  this->orientation = orientation;
  if (auto ui = get_ui()) {
    ui->install_panes();
  }
  this->last_extent = -1;
  revalidate();
  repaint();
}

void SplitPane::set_left_component(std::shared_ptr<Component> const &component) {
  if (this->left == component or (component and component == this->right)) {
    return;
  }
  if (this->left_pane) {
    remove(this->left_pane);
  }
  this->left = component;
  if (component) {
    this->left_pane = make_component<Panel>();
    this->left_pane->set_name("left pane");
    this->left_pane->set_layout(std::make_shared<BorderLayout>());
    this->left_pane->add(component, BorderLayout::CENTER);
    add(this->left_pane);
  } else {
    this->left_pane.reset();
  }
  if (auto ui = get_ui()) {
    ui->install_panes();
  }
  this->last_extent = -1;
  revalidate();
  repaint();
}

void SplitPane::set_right_component(std::shared_ptr<Component> const &component) {
  if (this->right == component or (component and component == this->left)) {
    return;
  }
  if (this->right_pane) {
    remove(this->right_pane);
  }
  this->right = component;
  if (component) {
    this->right_pane = make_component<Panel>();
    this->right_pane->set_name("right pane");
    this->right_pane->set_layout(std::make_shared<BorderLayout>());
    this->right_pane->add(component, BorderLayout::CENTER);
    add(this->right_pane);
  } else {
    this->right_pane.reset();
  }
  if (auto ui = get_ui()) {
    ui->install_panes();
  }
  this->last_extent = -1;
  revalidate();
  repaint();
}

std::shared_ptr<Component> SplitPane::get_left_pane() const {
  return this->left_pane;
}

std::shared_ptr<Component> SplitPane::get_right_pane() const {
  return this->right_pane;
}

void SplitPane::set_left_pane_border(std::shared_ptr<Border> const &border) {
  this->left_border = std::make_optional(border);
  if (this->orientation == Orientation::HORIZONTAL) {
    if (auto ui = get_ui()) {
      ui->install_panes();
    }
    revalidate();
    repaint();
  }
}

void SplitPane::set_right_pane_border(std::shared_ptr<Border> const &border) {
  this->right_border = std::make_optional(border);
  if (this->orientation == Orientation::HORIZONTAL) {
    if (auto ui = get_ui()) {
      ui->install_panes();
    }
    revalidate();
    repaint();
  }
}

void SplitPane::set_top_pane_border(std::shared_ptr<Border> const &border) {
  this->top_border = std::make_optional(border);
  if (this->orientation == Orientation::VERTICAL) {
    if (auto ui = get_ui()) {
      ui->install_panes();
    }
    revalidate();
    repaint();
  }
}

void SplitPane::set_bottom_pane_border(std::shared_ptr<Border> const &border) {
  this->bottom_border = std::make_optional(border);
  if (this->orientation == Orientation::VERTICAL) {
    if (auto ui = get_ui()) {
      ui->install_panes();
    }
    revalidate();
    repaint();
  }
}

void SplitPane::set_divider_rendered(bool rendered) {
  if (this->divider_rendered == rendered) {
    return;
  }
  this->divider_rendered = rendered;
  // The band's width changes with its visibility, so the panes move.
  revalidate();
  repaint();
}

bool SplitPane::can_drag() const {
  if (this->divider_rendered) {
    return true;
  }
  auto has_border = [](std::shared_ptr<Panel> const &pane) {
    return pane and pane->get_border();
  };
  return has_border(this->left_pane) or has_border(this->right_pane);
}

void SplitPane::set_divider_location(int location) {
  location = snap_location(location);
  // An explicit location is authoritative: the next layout keeps it as given
  // instead of reinterpreting it against the old extent, which on a backend
  // switch (cells to pixels) would read as a collapsed trailing side.
  this->location_overridden = true;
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
  revalidate();
  repaint();
}

int SplitPane::content_extent() const {
  return this->orientation == Orientation::HORIZONTAL ? get_width() - get_insets().left - get_insets().right : get_height() - get_insets().top - get_insets().bottom;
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
  if (not this->left_pane or not this->right_pane or not this->left_pane->is_visible() or not this->right_pane->is_visible()) {
    return { };
  }
  auto thickness = get_divider_width();
  if (thickness <= 0) {
    return { };
  }
  auto insets = get_insets();
  if (this->orientation == Orientation::HORIZONTAL) {
    auto x = this->left_pane->get_x() + this->left_pane->get_width();
    return { x, insets.top, thickness, std::max(0, get_height() - insets.top - insets.bottom) };

  }
  auto y = this->left_pane->get_y() + this->left_pane->get_height();
  return { insets.left, y, std::max(0, get_width() - insets.left - insets.right), thickness };
}

int SplitPane::get_divider_width() const {
  // A hidden divider is no band at all: the pane borders meet, and the seam
  // remains a one-cell drag target (see get_divider_hit_bounds).
  if (not this->divider_rendered) {
    return 0;
  }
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
  auto cell = screen.get_mouse_cell_size();
  if (get_divider_width() == 0) {
    // The frames meet; the seam keeps a one-cell drag target around it.
    if (not can_drag() or not this->left_pane or not this->right_pane) {
      return { };
    }
    auto insets = get_insets();
    if (this->orientation == Orientation::HORIZONTAL) {
      auto seam = this->left_pane->get_x() + this->left_pane->get_width();
      return Rectangle { seam - cell.width / 2, insets.top, cell.width, std::max(0, get_height() - insets.top - insets.bottom) } &
          Rectangle { 0, 0, get_width(), get_height() };
    }
    auto seam = this->left_pane->get_y() + this->left_pane->get_height();
    return Rectangle { insets.left, seam - cell.height / 2, std::max(0, get_width() - insets.left - insets.right), cell.height } &
        Rectangle { 0, 0, get_width(), get_height() };
  }
  auto divider = get_divider_bounds();
  if (divider.empty()) {
    return { };
  }
  // A band thinner than the terminal's reported mouse cell is widened to one
  // cell, so a reported cell centre can land on it. A band already one cell
  // thick is its own target: widening it past its edge would take the
  // neighbouring cell's centre from a control beside it (the scroll bar at a
  // pane edge).
  if (this->orientation == Orientation::HORIZONTAL) {
    auto missing = cell.width - divider.width;
    if (missing > 0) {
      divider.x -= missing / 2;
      divider.width += missing;
    }
  } else {
    auto missing = cell.height - divider.height;
    if (missing > 0) {
      divider.y -= missing / 2;
      divider.height += missing;
    }
  }
  return divider & Rectangle { 0, 0, get_width(), get_height() };
}

Component::MouseHit SplitPane::find_mouse_event_target(Rectangle const &cell) const {
  auto center_x = cell.x + cell.width / 2;
  auto center_y = cell.y + cell.height / 2;
  // A hidden divider puts the arrows on the pane borders, outside the divider
  // band; the split owns them before the pane or its content sees the cell.
  if (auto touch = get_one_touch()) {
    if (touch->leading.contains(center_x, center_y) or touch->trailing.contains(center_x, center_y)) {
      return MouseHit { const_cast<SplitPane *>(this)->shared_from_this(), 0, true, cell.width * cell.height };
    }
  }
  if (this->can_drag()) {
    auto divider = get_divider_hit_bounds();
    if (not divider.empty() and divider.contains(center_x, center_y)) {
      auto overlap = cell & divider;
      return MouseHit { const_cast<SplitPane *>(this)->shared_from_this(), 0, true, overlap.width * overlap.height };
    }
  }
  return Component::find_mouse_event_target(cell);
}

std::optional<SplitPane::OneTouch> SplitPane::get_one_touch() const {
  if (not this->one_touch or this->last_extent <= 0 or not this->left_pane or not this->right_pane or not this->left_pane->is_visible() or not this->right_pane->is_visible()) {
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

  if (this->divider_rendered) {
    auto divider = get_divider_bounds();
    if (divider.empty()) {
      return std::nullopt;
    }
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

  // A hidden divider draws the arrows on the facing edges of the panes'
  // borders; without a frame on either side there is no border to draw on.
  if (not this->left_pane->get_border() or not this->right_pane->get_border()) {
    return std::nullopt;
  }
  auto leading_bounds = this->left_pane->get_bounds();
  auto trailing_bounds = this->right_pane->get_bounds();
  auto clamp_x = [this](int x) {
    return std::clamp(x, 0, std::max(0, get_width() - 1));
  };
  auto clamp_y = [this](int y) {
    return std::clamp(y, 0, std::max(0, get_height() - 1));
  };
  // The pair is centered on the seam where the two pane borders meet: one
  // shared x (or y) keeps the stacked (or side-by-side) arrow plates aligned,
  // and the two cells stay apart so the glyphs never overlap.
  if (this->orientation == Orientation::HORIZONTAL) {
    auto rows = std::max(0, (leading_bounds.height - 2 * cell_height) / (2 * cell_height));
    auto row = clamp_y(leading_bounds.y + rows * cell_height);
    auto seam = leading_bounds.x + leading_bounds.width;
    auto x = clamp_x(seam - cell_width / 2);
    result.leading = { x, row, cell_width, cell_height };
    result.trailing = { x, row + cell_height, cell_width, cell_height };
  } else {
    auto columns = std::max(0, (leading_bounds.width - 2 * cell_width) / (2 * cell_width));
    auto column = clamp_x(leading_bounds.x + columns * cell_width);
    auto seam = leading_bounds.y + leading_bounds.height;
    auto y = clamp_y(seam - cell_height / 2);
    result.leading = { column, y, cell_width, cell_height };
    result.trailing = { column + cell_width, y, cell_width, cell_height };
  }
  return result;
}

void SplitPane::toggle_leading() {
  if (not this->left_pane or not this->right_pane) {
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
  if (not this->left_pane or not this->right_pane) {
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
  if (not this->can_drag()) {
    return false;
  }
  auto divider = get_divider_bounds();
  auto hit = get_divider_hit_bounds();
  if (auto touch = get_one_touch()) {
    auto leading_hit = touch->leading.contains(x, y);
    auto trailing_hit = touch->trailing.contains(x, y);
    if (touch->leading_collapsed) {
      // A collapsed side leaves the divider at its edge; the whole band and
      // the arrow on its border restore it.
      if (leading_hit or (not hit.empty() and hit.contains(x, y))) {
        toggle_leading();
        return true;
      }
    } else if (touch->trailing_collapsed) {
      if (trailing_hit or (not hit.empty() and hit.contains(x, y))) {
        toggle_trailing();
        return true;
      }
    } else if (leading_hit) {
      toggle_leading();
      return true;
    } else if (trailing_hit) {
      toggle_trailing();
      return true;
    }
  }
  if (hit.empty() or not hit.contains(x, y)) {
    return false;
  }
  auto horizontal = this->orientation == Orientation::HORIZONTAL;
  auto seam = 0;
  if (divider.empty()) {
    if (not this->left_pane) {
      return false;
    }
    seam = horizontal ? this->left_pane->get_x() + this->left_pane->get_width() : this->left_pane->get_y() + this->left_pane->get_height();
  } else {
    seam = horizontal ? divider.x : divider.y;
  }
  this->grab_offset = (horizontal ? x : y) - seam;
  this->dragging = true;
  register_drag_observer();
  return true;
}

void SplitPane::paint(Graphics &g) {
  Component::paint(g);
  if (not this->divider_rendered) {
    if (auto ui = get_ui()) {
      ui->paint_one_touch(g, *this);
    }
  }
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

  auto leading = this->left_pane and this->left_pane->is_visible() ? this->left_pane : nullptr;
  auto trailing = this->right_pane and this->right_pane->is_visible() ? this->right_pane : nullptr;
  if (not leading or not trailing) {
    if (leading) {
      leading->set_bounds(x0, y0, width, height);
    } else if (trailing) {
      trailing->set_bounds(x0, y0, width, height);
    }
    this->last_extent = horizontal ? width : height;
    this->location_overridden = false;
    return;
  }

  auto divider = get_divider_width();
  auto extent = horizontal ? width : height;
  auto available = std::max(0, extent - divider);

  // A resize shares its delta through the weight, but a side the user
  // collapsed stays collapsed and keeps the divider at its edge. A location
  // set explicitly since the last layout is kept as given.
  if (this->last_extent >= 0 and this->last_extent != extent and not this->location_overridden) {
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
  this->location_overridden = false;
  this->last_extent = extent;

  auto location = std::clamp(this->divider_location, 0, available);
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
  auto leading = this->pane.left_pane and this->pane.left_pane->is_visible() ? this->pane.left_pane : nullptr;
  auto trailing = this->pane.right_pane and this->pane.right_pane->is_visible() ? this->pane.right_pane : nullptr;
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
  auto leading = this->pane.left_pane and this->pane.left_pane->is_visible() ? this->pane.left_pane : nullptr;
  auto trailing = this->pane.right_pane and this->pane.right_pane->is_visible() ? this->pane.right_pane : nullptr;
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
