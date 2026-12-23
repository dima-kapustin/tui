#include <tui++/lookandfeel/TabbedPaneUI.h>

#include <tui++/ActionMap.h>
#include <tui++/Graphics.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/InputMap.h>
#include <tui++/Insets.h>
#include <tui++/KeyStroke.h>
#include <tui++/Screen.h>
#include <tui++/TabbedPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LazyActionMap.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace tui::laf {

// The theme keys of the tabbed pane's keyboard resources. One pair of maps
// serves every pane: the resources belong to the look-and-feel and resolve
// the acting pane per event.
constexpr std::string_view ACTION_MAP_KEY = "TabbedPane.ActionMap";
constexpr std::string_view ANCESTOR_INPUT_MAP_KEY = "TabbedPane.AncestorInputMap";
const std::string NEXT_TAB = "select_next_tab";
const std::string PREVIOUS_TAB = "select_previous_tab";

namespace {

constexpr std::string_view ELLIPSIS = "\xE2\x80\xA6";

struct TabGeometry {
  Rectangle strip;
  std::vector<Rectangle> tabs;
  Rectangle content;
};

Insets tab_margin(Component const *c) {
  return LookAndFeel::get<Insets>(c, "TabbedPane.Tab.Margin", Insets { 0, 1, 0, 1 });
}

// The tab strip, one rectangle per tab and the content rectangle, inside the
// pane's border insets.
//
//   - HORIZONTAL: the strip spans the top; tabs take their natural title
//     width, shrink when the strip is too short, and when even the minimum
//     width (an ellipsis plus the margins) does not fit every tab, a run of
//     them is shown around the selected tab.
//   - VERTICAL: the strip is a left column as wide as the widest title; the
//     tabs stack at line height and the visible run follows the selection the
//     same way when the column is too short.
//   - A tab outside the visible run keeps an empty rectangle, so hit testing
//     and painting skip it.
TabGeometry compute_geometry(TabbedPane const &pane, TextMetrics const &metrics, Insets const &margin) {
  TabGeometry geometry;
  auto const insets = pane.get_insets();
  auto const area = Rectangle {
    insets.left, insets.top,
    std::max(0, pane.get_width() - insets.width()),
    std::max(0, pane.get_height() - insets.height())
  };
  auto const count = pane.get_tab_count();
  geometry.tabs.resize(count);
  if (area.empty()) {
    geometry.content = area;
    return geometry;
  }
  if (count == 0) {
    geometry.content = area;
    return geometry;
  }

  auto const line = std::max(1, metrics.get_line_height());
  auto const tab_height = line + margin.height();
  auto const selected = pane.get_selected_index();
  if (pane.get_orientation() == Orientation::HORIZONTAL) {
    auto const thickness = std::min(area.height, tab_height);
    geometry.strip = Rectangle { area.x, area.y, area.width, thickness };
    geometry.content = Rectangle { area.x, area.y + thickness, area.width, std::max(0, area.height - thickness) };

    auto natural = std::vector<int>(count, 0);
    auto widths = std::vector<int>(count, 0);
    auto total = int64_t { 0 };
    for (auto i = size_t { 0 }; i < count; ++i) {
      natural[i] = std::max(1, metrics.get_width(pane.get_title_at(i)) + margin.width());
      total += natural[i];
    }
    auto const minimum = std::min(area.width, std::max(1, metrics.get_width(ELLIPSIS) + margin.width()));
    auto const needed = int64_t(count) * minimum;
    if (total <= area.width) {
      widths = natural;
    } else if (needed <= area.width) {
      // Share the space left by the minimum widths by each tab's demand above
      // the minimum; the rounded-down shares leave fewer units than tabs, so
      // the leftover pass gives one unit to a tab that still has room.
      auto const extra_space = int64_t(area.width) - needed;
      auto const extra_natural = total - needed;
      auto used = int64_t { 0 };
      for (auto i = size_t { 0 }; i < count; ++i) {
        auto const share = int64_t(natural[i] - minimum) * extra_space / extra_natural;
        widths[i] = minimum + int(share);
        used += widths[i];
      }
      auto leftover = int(int64_t(area.width) - used);
      while (leftover > 0) {
        for (auto i = size_t { 0 }; i < count and leftover > 0; ++i) {
          if (widths[i] < natural[i]) {
            ++widths[i];
            --leftover;
          }
        }
      }
    } else {
      auto const visible = std::max<size_t>(1, std::min(count, size_t(area.width) / size_t(minimum)));
      auto const anchor = selected.value_or(0);
      auto const first = std::min(anchor >= visible ? anchor - visible + 1 : size_t { 0 }, count - visible);
      for (auto i = first; i < first + visible; ++i) {
        widths[i] = minimum;
      }
    }
    auto x = area.x;
    for (auto i = size_t { 0 }; i < count; ++i) {
      if (widths[i] <= 0) {
        continue;
      }
      auto const width_here = std::min(widths[i], std::max(0, area.right() - x));
      if (width_here <= 0) {
        break;
      }
      geometry.tabs[i] = Rectangle { x, area.y, width_here, thickness };
      x += width_here;
    }
  } else {
    auto column_width = 0;
    for (auto i = size_t { 0 }; i < count; ++i) {
      column_width = std::max(column_width, metrics.get_width(pane.get_title_at(i)) + margin.width());
    }
    column_width = std::min(area.width, std::max(1, column_width));
    geometry.strip = Rectangle { area.x, area.y, column_width, area.height };
    geometry.content = Rectangle { area.x + column_width, area.y, std::max(0, area.width - column_width), area.height };

    auto const visible = std::max<size_t>(1, std::min(count, size_t(area.height) / size_t(tab_height)));
    auto const anchor = selected.value_or(0);
    auto const first = std::min(anchor >= visible ? anchor - visible + 1 : size_t { 0 }, count - visible);
    auto y = area.y;
    for (auto i = first; i < first + visible; ++i) {
      auto const height_here = std::min(tab_height, std::max(0, area.bottom() - y));
      if (height_here <= 0) {
        break;
      }
      geometry.tabs[i] = Rectangle { area.x, y, column_width, height_here };
      y += height_here;
    }
  }
  return geometry;
}

// The pane's preferred or minimum size: the strip plus the selected content,
// laid out along the orientation's axis.
Dimension measure_pane(TabbedPane const &pane, Component const &c, TextMetrics const &metrics, Insets const &margin, bool minimum) {
  auto const insets = c.get_insets();
  auto const line = std::max(1, metrics.get_line_height());
  auto const tab_height = line + margin.height();
  auto const count = pane.get_tab_count();
  auto const horizontal = pane.get_orientation() == Orientation::HORIZONTAL;
  auto strip_width = 0;
  auto strip_height = 0;
  if (count > 0) {
    if (horizontal) {
      for (auto i = size_t { 0 }; i < count; ++i) {
        strip_width += metrics.get_width(pane.get_title_at(i)) + margin.width();
      }
      strip_height = tab_height;
    } else {
      for (auto i = size_t { 0 }; i < count; ++i) {
        strip_width = std::max(strip_width, metrics.get_width(pane.get_title_at(i)) + margin.width());
      }
      auto const rows = std::min<size_t>(count, size_t(std::numeric_limits<int>::max() / std::max(1, tab_height)));
      strip_height = int(rows) * tab_height;
    }
  }
  auto content = Dimension { 0, 0 };
  if (auto index = pane.get_selected_index()) {
    if (auto component = pane.get_component_at(*index)) {
      content = minimum ? component->get_minimum_size() : component->get_preferred_size();
    }
  }
  auto const width = insets.width() + (horizontal ? std::max(strip_width, content.width) : strip_width + content.width);
  auto const height = insets.height() + (horizontal ? strip_height + content.height : std::max(strip_height, content.height));
  return Dimension { std::max(1, width), std::max(1, height) };
}

}

TabbedPaneUI::~TabbedPaneUI() = default;

void TabbedPaneUI::install_ui(std::shared_ptr<Component> const &c) {
  this->tabbed_pane = static_cast<TabbedPane *>(c.get());
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "TabbedPane.BackgroundColor", "TabbedPane.ForegroundColor");
  LookAndFeel::install(c.get(), "TabAlignment", parse_horizontal_alignment(
      LookAndFeel::get<std::string>(c.get(), "TabbedPane.Tab.Alignment", "CENTER"), HorizontalAlignment::CENTER));
  this->mouse_pressed_listener = forward_to_ui<TabbedPaneUI>(std::weak_ptr<Component> { c }, &TabbedPaneUI::on_mouse_pressed);
  this->tabbed_pane->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  install_keyboard_actions();
}

void TabbedPaneUI::uninstall_ui(std::shared_ptr<Component> const &) {
  if (this->tabbed_pane) {
    this->tabbed_pane->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  }
  this->tabbed_pane = nullptr;
}

void TabbedPaneUI::install_keyboard_actions() {
  auto action_map = LookAndFeel::get<std::shared_ptr<ActionMap>>(ACTION_MAP_KEY);
  if (not action_map) {
    action_map = LookAndFeel::make_theme_resource<LazyActionMap>(load_action_map);
    LookAndFeel::put(ACTION_MAP_KEY, action_map);
  }
  LookAndFeel::replace_action_map(this->tabbed_pane, action_map);

  auto input_map = LookAndFeel::get<std::shared_ptr<InputMap>>(ANCESTOR_INPUT_MAP_KEY);
  if (not input_map) {
    input_map = LookAndFeel::make_theme_resource<InputMap>();
    input_map->emplace(KeyStroke(KeyEvent::VK_PAGE_DOWN, InputEvent::CTRL_DOWN), NEXT_TAB);
    input_map->emplace(KeyStroke(KeyEvent::VK_PAGE_UP, InputEvent::CTRL_DOWN), PREVIOUS_TAB);
    LookAndFeel::put(ANCESTOR_INPUT_MAP_KEY, input_map);
  }
  // The pane itself takes the focus (a click on a tab focuses it), and the key
  // lookup checks only the focus owner's own WHEN_FOCUSED map before walking
  // its ancestors, so the same strokes go on both maps: on the ancestor map
  // they also fire while a content component inside the selected tab holds
  // the focus.
  LookAndFeel::replace_input_map(this->tabbed_pane, Component::WHEN_FOCUSED, input_map);
  LookAndFeel::replace_input_map(this->tabbed_pane, Component::WHEN_ANCESTOR_OF_FOCUSED_COMPONENT, input_map);
}

void TabbedPaneUI::load_action_map(LazyActionMap &map) {
  map.emplace(NEXT_TAB, [](ActionEvent &e) {
    std::static_pointer_cast<TabbedPane>(e.source)->select_next_tab();
  });
  map.emplace(PREVIOUS_TAB, [](ActionEvent &e) {
    std::static_pointer_cast<TabbedPane>(e.source)->select_previous_tab();
  });
}

void TabbedPaneUI::on_mouse_pressed(MousePressEvent &e) {
  if (not this->tabbed_pane) {
    return;
  }
  if (e.id != MousePressEvent::MOUSE_PRESSED or e.button != MouseEvent::LEFT_BUTTON or not this->tabbed_pane->is_enabled()) {
    return;
  }
  auto const index = get_tab_index_at(*this->tabbed_pane, e.x, e.y);
  if (not index or not this->tabbed_pane->is_tab_enabled_at(*index)) {
    return;
  }
  if (this->tabbed_pane->is_focusable()) {
    this->tabbed_pane->request_focus(FocusEvent::Cause::MOUSE_EVENT);
  }
  this->tabbed_pane->set_selected_index(*index);
  e.consume();
}

std::optional<Dimension> TabbedPaneUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return std::nullopt;
  }
  auto const &pane = static_cast<TabbedPane const &>(*c);
  return measure_pane(pane, *c, *metrics, tab_margin(c.get()), false);
}

std::optional<Dimension> TabbedPaneUI::get_minimum_size(std::shared_ptr<const Component> const &c) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return std::nullopt;
  }
  auto const &pane = static_cast<TabbedPane const &>(*c);
  return measure_pane(pane, *c, *metrics, tab_margin(c.get()), true);
}

Rectangle TabbedPaneUI::get_tab_area_bounds(TabbedPane const &pane) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return { };
  }
  return compute_geometry(pane, *metrics, tab_margin(&pane)).strip;
}

Rectangle TabbedPaneUI::get_tab_bounds(TabbedPane const &pane, size_t index) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics or index >= pane.get_tab_count()) {
    return { };
  }
  return compute_geometry(pane, *metrics, tab_margin(&pane)).tabs[index];
}

Rectangle TabbedPaneUI::get_content_bounds(TabbedPane const &pane) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return { 0, 0, pane.get_width(), pane.get_height() };
  }
  return compute_geometry(pane, *metrics, tab_margin(&pane)).content;
}

std::optional<size_t> TabbedPaneUI::get_tab_index_at(TabbedPane const &pane, int x, int y) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return std::nullopt;
  }
  auto const geometry = compute_geometry(pane, *metrics, tab_margin(&pane));
  for (auto i = size_t { 0 }; i < geometry.tabs.size(); ++i) {
    if (geometry.tabs[i].contains(x, y)) {
      return i;
    }
  }
  return std::nullopt;
}

void TabbedPaneUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &pane = static_cast<TabbedPane const &>(*c);
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto const margin = tab_margin(c.get());
  auto const geometry = compute_geometry(pane, *metrics, margin);

  auto const background = c->get_background_color().value_or(Color { 0, 0, 0 });
  auto const foreground = c->get_foreground_color().value_or(Color { WHITE_COLOR });
  auto const tab_background = LookAndFeel::get<std::optional<Color>>(&pane, "TabbedPane.Tab.BackgroundColor").value_or(background);
  auto const tab_foreground = LookAndFeel::get<std::optional<Color>>(&pane, "TabbedPane.Tab.ForegroundColor").value_or(foreground);
  auto const selected_background = LookAndFeel::get<std::optional<Color>>(&pane, "TabbedPane.Tab.SelectedBackgroundColor").value_or(Color { 0, 0, 128 });
  auto const selected_foreground = LookAndFeel::get<std::optional<Color>>(&pane, "TabbedPane.Tab.SelectedForegroundColor").value_or(WHITE_COLOR);
  auto const disabled_foreground = LookAndFeel::get<std::optional<Color>>(&pane, "TabbedPane.Tab.DisabledForegroundColor").value_or(tab_foreground);

  auto const selected = pane.get_selected_index();
  auto const focused = c->is_focus_owner();
  auto const count = pane.get_tab_count();
  for (auto i = size_t { 0 }; i < count; ++i) {
    auto const &bounds = geometry.tabs[i];
    if (bounds.empty()) {
      continue;
    }
    auto const is_selected = selected and *selected == i;
    auto const fill = is_selected ? selected_background : tab_background;
    g.set_background_color(fill);
    g.fill_rect(bounds);

    auto const inner = Rectangle {
      bounds.x + margin.left, bounds.y + margin.top,
      std::max(0, bounds.width - margin.width()),
      std::max(0, bounds.height - margin.height())
    };
    if (inner.empty()) {
      continue;
    }
    auto const text = metrics->elide(pane.get_title_at(i), inner.width);
    if (text.empty()) {
      continue;
    }
    auto const text_width = metrics->get_width(text);
    auto const alignment = pane.get_tab_alignment();
    auto text_x = inner.x;
    if (alignment == HorizontalAlignment::CENTER) {
      text_x += std::max(0, (inner.width - text_width) / 2);
    } else if (alignment == HorizontalAlignment::RIGHT or alignment == HorizontalAlignment::TRAILING) {
      text_x += std::max(0, inner.width - text_width);
    }
    auto const text_y = inner.y + std::max(0, (inner.height - metrics->get_line_height()) / 2);
    auto const text_color = not pane.is_tab_enabled_at(i) ? disabled_foreground : (is_selected ? selected_foreground : tab_foreground);
    auto const attributes = is_selected and focused ? std::optional<Attributes> { Attribute::UNDERLINE } : std::nullopt;
    g.set_background_color(fill);
    g.set_foreground_color(text_color);
    g.draw_string(text, text_x, text_y, attributes);
  }
}

}
