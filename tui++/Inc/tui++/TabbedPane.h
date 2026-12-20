#pragma once

#include <tui++/Component.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/Orientation.h>
#include <tui++/Rectangle.h>
#include <tui++/SingleSelectionModel.h>

#include <tui++/event/ChangeEvent.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

namespace laf {
class TabbedPaneUI;
}

// A tabbed pane: a strip of titled tabs and the selected tab's component in
// the content area. The strip runs across the top (HORIZONTAL) or down the
// left edge (VERTICAL); the other tab components stay hidden, so paint, mouse
// hit-testing and focus traversal see only the selected content.
//
//   - Tabs are added through add_tab/insert_tab and own their component as a
//     direct child; a null component leaves a title-only tab, and the same
//     component cannot back two tabs. Removing a tab detaches its component
//     and restores its visibility.
//   - The selection is a SingleSelectionModel index; an out-of-range index
//     reads as no selection and clears when written through the model. The
//     first tab selects itself; inserting at or before the selection keeps
//     the same tab selected, and removing the selected tab selects the next
//     one (the previous one when it was last).
//   - Mouse clicks and Ctrl+PageUp/PageDown select enabled tabs; disabled
//     tabs are skipped by the keys and ignored by the mouse. A ChangeEvent
//     fires once per selection or tab-list change.
//   - Tab titles align left, center or right inside their tab (the theme's
//     "TabbedPane.Tab.Alignment", overridable with set_tab_alignment).
//   - The tab strip and content rectangle come from TabbedPaneUI; a strip
//     too short for every title elides them and shifts the visible run to
//     keep the selected tab inside.
class TabbedPane: public ComponentExtension<Component, ChangeEvent> {
  using base = ComponentExtension<Component, ChangeEvent>;

public:
  void add_tab(std::string const &title, std::shared_ptr<Component> const &component = { });
  void insert_tab(size_t index, std::string const &title, std::shared_ptr<Component> const &component = { });
  void remove_tab(size_t index);
  void remove_all_tabs();

  size_t get_tab_count() const {
    return this->tabs.size();
  }

  std::string get_title_at(size_t index) const;
  void set_title_at(size_t index, std::string const &title);
  std::shared_ptr<Component> get_component_at(size_t index) const;
  std::optional<size_t> index_of_tab(std::string_view title) const;
  std::optional<size_t> index_of_component(std::shared_ptr<Component> const &component) const;
  void set_tab_enabled_at(size_t index, bool enabled);
  bool is_tab_enabled_at(size_t index) const;

  // The selection model is the one source of the selected index; replacing it
  // re-attaches the pane's listener and adopts the new model's selection.
  std::shared_ptr<SingleSelectionModel> get_selection_model() const {
    return this->selection_model;
  }
  void set_selection_model(std::shared_ptr<SingleSelectionModel> const &model);

  std::optional<size_t> get_selected_index() const;
  void set_selected_index(std::optional<size_t> index);
  std::shared_ptr<Component> get_selected_component() const;
  void set_selected_component(std::shared_ptr<Component> const &component);

  // Move the selection to the next/previous enabled tab, wrapping around; a
  // pane with no selection starts at the first (next) or last (previous) tab.
  void select_next_tab();
  void select_previous_tab();

  // HORIZONTAL puts the tab strip across the top, VERTICAL down the left
  // edge; the content area takes the rest of the pane.
  void set_orientation(Orientation orientation);
  Orientation get_orientation() const {
    return this->orientation;
  }

  // The alignment of each tab's title inside its tab: LEFT, CENTER (the
  // theme default) or RIGHT; LEADING/TRAILING follow LEFT/RIGHT. A program
  // value wins over a later theme change.
  void set_tab_alignment(HorizontalAlignment alignment);
  HorizontalAlignment get_tab_alignment() const {
    return this->tab_alignment;
  }

  // The tab strip, one tab's rectangle (empty outside the visible run) and
  // the content area, all in the pane's coordinates and inside its insets.
  Rectangle get_tab_area_bounds() const;
  Rectangle get_tab_bounds(size_t index) const;
  Rectangle get_content_bounds() const;
  std::optional<size_t> get_tab_index_at(int x, int y) const;
  std::optional<size_t> get_tab_index_at(Point const &p) const {
    return get_tab_index_at(p.x, p.y);
  }

  std::shared_ptr<laf::TabbedPaneUI> get_ui() const;

  std::string to_string() const override;

protected:
  TabbedPane();

  void init() override;
  void do_layout() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  struct Tab {
    std::string title;
    std::shared_ptr<Component> component;
    bool enabled = true;
  };

  void selection_changed();
  void notify_changed();
  void sync_content_visibility();
  void step_selection(bool forward);

  Property<HorizontalAlignment> tab_alignment { this, "TabAlignment", HorizontalAlignment::CENTER };
  std::vector<Tab> tabs;
  std::shared_ptr<SingleSelectionModel> selection_model = std::make_shared<SingleSelectionModel>();
  ChangeListener selection_listener;
  Orientation orientation = Orientation::HORIZONTAL;
  // Set while a structural change writes the selection model so its own
  // ChangeEvent does not run the notification path twice.
  bool updating = false;
};

}
