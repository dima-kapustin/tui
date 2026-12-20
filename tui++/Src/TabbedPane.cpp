#include <tui++/TabbedPane.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TabbedPaneUI.h>

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace tui {

TabbedPane::TabbedPane() = default;

void TabbedPane::init() {
  base::init();
  this->selection_listener = [this](ChangeEvent &) {
    selection_changed();
  };
  this->selection_model->add_listener(this->selection_listener);
}

std::shared_ptr<laf::ComponentUI> TabbedPane::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

std::shared_ptr<laf::TabbedPaneUI> TabbedPane::get_ui() const {
  auto ui = this->ui.value();
  return ui ? std::static_pointer_cast<laf::TabbedPaneUI>(ui) : nullptr;
}

// ---- tabs ----

void TabbedPane::add_tab(std::string const &title, std::shared_ptr<Component> const &component) {
  insert_tab(this->tabs.size(), title, component);
}

void TabbedPane::insert_tab(size_t index, std::string const &title, std::shared_ptr<Component> const &component) {
  if (index > this->tabs.size()) {
    index = this->tabs.size();
  }
  if (component and index_of_component(component)) {
    throw std::runtime_error("Component already belongs to a tab");
  }
  // Add the child before recording the tab so a rejected component (a window,
  // a cycle) leaves the tab list untouched.
  if (component) {
    add(component);
  }
  auto const selected = get_selected_index();
  this->tabs.insert(std::next(this->tabs.begin(), index), Tab { title, component, true });
  this->updating = true;
  if (this->tabs.size() == 1) {
    this->selection_model->set_selected_index(0);
  } else if (selected and index <= *selected) {
    this->selection_model->set_selected_index(*selected + 1);
  }
  this->updating = false;
  notify_changed();
}

void TabbedPane::remove_tab(size_t index) {
  if (index >= this->tabs.size()) {
    return;
  }
  auto const removed = this->tabs[index].component;
  auto const selected = get_selected_index();
  this->tabs.erase(std::next(this->tabs.begin(), index));
  if (removed) {
    remove(removed);
    // The pane hid the component while it was an unselected tab; detaching it
    // restores the default visibility for a program that reuses it.
    removed->set_visible(true);
  }
  this->updating = true;
  if (selected) {
    if (index < *selected) {
      this->selection_model->set_selected_index(*selected - 1);
    } else if (index == *selected) {
      if (this->tabs.empty()) {
        this->selection_model->set_selected_index(SingleSelectionModel::NO_SELECTION);
      } else {
        this->selection_model->set_selected_index(std::min(index, this->tabs.size() - 1));
      }
    }
  }
  this->updating = false;
  notify_changed();
}

void TabbedPane::remove_all_tabs() {
  if (this->tabs.empty()) {
    return;
  }
  auto removed = std::move(this->tabs);
  this->tabs.clear();
  this->updating = true;
  this->selection_model->set_selected_index(SingleSelectionModel::NO_SELECTION);
  this->updating = false;
  for (auto &&tab : removed) {
    if (tab.component) {
      remove(tab.component);
      tab.component->set_visible(true);
    }
  }
  notify_changed();
}

std::string TabbedPane::get_title_at(size_t index) const {
  return this->tabs.at(index).title;
}

void TabbedPane::set_title_at(size_t index, std::string const &title) {
  auto &tab = this->tabs.at(index);
  if (tab.title == title) {
    return;
  }
  tab.title = title;
  invalidate();
  revalidate();
  repaint();
}

std::shared_ptr<Component> TabbedPane::get_component_at(size_t index) const {
  return this->tabs.at(index).component;
}

std::optional<size_t> TabbedPane::index_of_tab(std::string_view title) const {
  for (auto i = size_t { 0 }; i < this->tabs.size(); ++i) {
    if (this->tabs[i].title == title) {
      return i;
    }
  }
  return std::nullopt;
}

std::optional<size_t> TabbedPane::index_of_component(std::shared_ptr<Component> const &component) const {
  if (not component) {
    return std::nullopt;
  }
  for (auto i = size_t { 0 }; i < this->tabs.size(); ++i) {
    if (this->tabs[i].component == component) {
      return i;
    }
  }
  return std::nullopt;
}

void TabbedPane::set_tab_enabled_at(size_t index, bool enabled) {
  auto &tab = this->tabs.at(index);
  if (tab.enabled == enabled) {
    return;
  }
  tab.enabled = enabled;
  repaint();
}

bool TabbedPane::is_tab_enabled_at(size_t index) const {
  return this->tabs.at(index).enabled;
}

// ---- selection ----

void TabbedPane::set_selection_model(std::shared_ptr<SingleSelectionModel> const &model) {
  auto next = model ? model : std::make_shared<SingleSelectionModel>();
  if (next == this->selection_model) {
    return;
  }
  if (this->selection_listener) {
    this->selection_model->remove_listener(this->selection_listener);
  }
  this->selection_model = next;
  if (this->selection_listener) {
    this->selection_model->add_listener(this->selection_listener);
    selection_changed();
  }
}

std::optional<size_t> TabbedPane::get_selected_index() const {
  auto const index = this->selection_model->get_selected_index();
  if (index == SingleSelectionModel::NO_SELECTION or index >= this->tabs.size()) {
    return std::nullopt;
  }
  return index;
}

void TabbedPane::set_selected_index(std::optional<size_t> index) {
  if (index and *index >= this->tabs.size()) {
    index.reset();
  }
  this->selection_model->set_selected_index(index.value_or(SingleSelectionModel::NO_SELECTION));
}

std::shared_ptr<Component> TabbedPane::get_selected_component() const {
  if (auto index = get_selected_index()) {
    return this->tabs[*index].component;
  }
  return { };
}

void TabbedPane::set_selected_component(std::shared_ptr<Component> const &component) {
  if (not component) {
    set_selected_index(std::nullopt);
    return;
  }
  if (auto index = index_of_component(component)) {
    set_selected_index(*index);
  }
}

void TabbedPane::select_next_tab() {
  step_selection(true);
}

void TabbedPane::select_previous_tab() {
  step_selection(false);
}

void TabbedPane::step_selection(bool forward) {
  auto const count = this->tabs.size();
  if (count == 0) {
    return;
  }
  auto const current = get_selected_index();
  if (not current) {
    for (auto i = size_t { 0 }; i < count; ++i) {
      auto const index = forward ? i : count - 1 - i;
      if (this->tabs[index].enabled) {
        set_selected_index(index);
        return;
      }
    }
    return;
  }
  for (auto step = size_t { 1 }; step <= count; ++step) {
    auto const index = forward ? (*current + step) % count : (*current + count - step % count) % count;
    if (this->tabs[index].enabled) {
      set_selected_index(index);
      return;
    }
  }
}

void TabbedPane::selection_changed() {
  if (this->updating) {
    return;
  }
  auto const index = this->selection_model->get_selected_index();
  if (index != SingleSelectionModel::NO_SELECTION and index >= this->tabs.size()) {
    this->updating = true;
    this->selection_model->set_selected_index(SingleSelectionModel::NO_SELECTION);
    this->updating = false;
  }
  notify_changed();
}

void TabbedPane::notify_changed() {
  sync_content_visibility();
  invalidate();
  revalidate();
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

void TabbedPane::sync_content_visibility() {
  auto const selected = get_selected_index();
  for (auto i = size_t { 0 }; i < this->tabs.size(); ++i) {
    if (auto const &component = this->tabs[i].component) {
      component->set_visible(selected and *selected == i);
    }
  }
}

// ---- layout and geometry ----

void TabbedPane::set_orientation(Orientation orientation) {
  if (this->orientation == orientation) {
    return;
  }
  this->orientation = orientation;
  invalidate();
  revalidate();
  repaint();
}

void TabbedPane::set_tab_alignment(HorizontalAlignment alignment) {
  if (this->tab_alignment == alignment) {
    return;
  }
  // Write through the property's untyped setter: it marks the value as set
  // by the program, so a later theme reinstall leaves the override alone.
  this->tab_alignment.set_value(PropertyValue { alignment });
  repaint();
}

void TabbedPane::do_layout() {
  base::do_layout();
  auto const selected = get_selected_index();
  if (not selected) {
    return;
  }
  auto const component = this->tabs[*selected].component;
  if (not component) {
    return;
  }
  auto const content = get_content_bounds();
  component->set_bounds(content.x, content.y, content.width, content.height);
}

Rectangle TabbedPane::get_tab_area_bounds() const {
  if (auto ui = get_ui()) {
    return ui->get_tab_area_bounds(*this);
  }
  return { };
}

Rectangle TabbedPane::get_tab_bounds(size_t index) const {
  if (index >= this->tabs.size()) {
    return { };
  }
  if (auto ui = get_ui()) {
    return ui->get_tab_bounds(*this, index);
  }
  return { };
}

Rectangle TabbedPane::get_content_bounds() const {
  if (auto ui = get_ui()) {
    return ui->get_content_bounds(*this);
  }
  return { 0, 0, get_width(), get_height() };
}

std::optional<size_t> TabbedPane::get_tab_index_at(int x, int y) const {
  if (auto ui = get_ui()) {
    return ui->get_tab_index_at(*this, x, y);
  }
  return std::nullopt;
}

std::string TabbedPane::to_string() const {
  return describe("tabbed pane");
}

}
