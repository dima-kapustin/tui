#pragma once

#include <tui++/Rectangle.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/MouseEvent.h>

#include <cstddef>
#include <memory>
#include <optional>

namespace tui {
class Component;
class TabbedPane;
}

namespace tui::laf {

class LazyActionMap;

// The look of a TabbedPane: the tab strip and the content rectangle, the tab
// labels, the selected/unselected/disabled tab colors from the theme's
// "TabbedPane.Tab.*" keys, and the mouse and keyboard gestures that select a
// tab. The component keeps the tabs, the selection model and the content
// visibility; the delegate computes the geometry, paints it and attaches the
// listeners in install_ui.
class TabbedPaneUI: public ComponentUI {
  TabbedPane *tabbed_pane = nullptr;
  MousePressedListener mouse_pressed_listener;

public:
  virtual ~TabbedPaneUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;
  virtual std::optional<Dimension> get_minimum_size(std::shared_ptr<const Component> const &c) const override;

  // Geometry shared by the pane's layout, the delegate's hit test and tests.
  // A tab outside the visible run (the strip does not hold every minimum
  // width) has an empty rectangle.
  Rectangle get_tab_area_bounds(TabbedPane const &pane) const;
  Rectangle get_tab_bounds(TabbedPane const &pane, size_t index) const;
  Rectangle get_content_bounds(TabbedPane const &pane) const;
  std::optional<size_t> get_tab_index_at(TabbedPane const &pane, int x, int y) const;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void on_mouse_pressed(MousePressEvent &e);
  void install_keyboard_actions();
  static void load_action_map(LazyActionMap &map);
};

}
