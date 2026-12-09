#pragma once

// List - the rows of a ListModel: a single-row or multi-row selection, a cell
// renderer painting each row, and the Scrollable contract so a ScrollPane
// scrolls it by rows.
//
// The selection lives in a ListSelectionModel (one row, one interval or any
// set); a change fires that model's ChangeEvent, which scrolls the lead row
// into view and repaints. A mouse press selects a row (Shift extends the
// interval from the anchor, Ctrl toggles), and a release over the pressed row
// fires an ActionEvent -- the pick gesture a dropdown commits.
//
// A model's ChangeEvent re-measures the content (the widest row through the
// renderer, the item count times the row height), clamps the selection to the
// new item count and repaints.

#include <tui++/Component.h>
#include <tui++/ListModel.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Scrollable.h>
#include <tui++/list/ListCellRenderer.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <cstddef>
#include <memory>
#include <optional>

namespace tui {

namespace laf {
class ListUI;
}

class Viewport;

// The list receives keys through this forwarder (see List.cpp): it is
// registered on the list's owning window and forwards to the list while the
// list is the keyboard focus owner.
class ListKeyForwarder;

class List: public ComponentExtension<Component, ActionEvent>, public Scrollable {
  using base = ComponentExtension<Component, ActionEvent>;

  std::shared_ptr<ListModel> model;
  std::shared_ptr<ListSelectionModel> selection_model;
  std::shared_ptr<ListCellRenderer> cell_renderer;

  ChangeListener model_listener;
  ChangeListener selection_listener;

  std::shared_ptr<ListKeyForwarder> key_forwarder;

  // The row under the press and the press's modifiers: the release over the
  // same row fires the ActionEvent with them.
  std::optional<size_t> pressed_index;
  InputEvent::Modifiers pressed_modifiers = InputEvent::NO_MODIFIERS;

public:
  std::shared_ptr<laf::ListUI> get_ui() const;

  ~List() override = default;

  // ---- model ----

  std::shared_ptr<ListModel> get_model() const {
    return this->model;
  }

  void set_model(std::shared_ptr<ListModel> const &model);

  size_t get_item_count() const {
    return this->model->get_size();
  }

  // ---- selection ----

  std::shared_ptr<ListSelectionModel> get_selection_model() const {
    return this->selection_model;
  }

  void set_selection_model(std::shared_ptr<ListSelectionModel> const &model);

  // The first selected row, or nullopt when none. A multi-selection's other
  // rows are get_selection_model()->get_selected_indices().
  std::optional<size_t> get_selected_index() const {
    auto index = this->selection_model->get_min_selection_index();
    return index == ListSelectionModel::NO_SELECTION ? std::nullopt : std::optional<size_t> { index };
  }

  void set_selected_index(std::optional<size_t> index);

  // ---- rendering ----

  std::shared_ptr<ListCellRenderer> get_cell_renderer() const {
    return this->cell_renderer;
  }

  void set_cell_renderer(std::shared_ptr<ListCellRenderer> const &renderer);

  // ---- geometry ----

  // The row at local y, or nullopt past the last item.
  std::optional<size_t> get_index_at(int y) const;

  // The nearest ancestor Viewport, if any.
  std::shared_ptr<Viewport> get_viewport() const;

  // Scrolls the lead (or the first) selected row into the viewport.
  void scroll_to_selected();

  // Re-measures the content and publishes it to the enclosing viewport.
  void refresh_view_size();

  // ---- Scrollable ----

  Dimension get_preferred_scrollable_viewport_size() const override;
  int get_scrollable_unit_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  int get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  bool get_scrollable_tracks_viewport_width() const override;
  bool get_scrollable_tracks_viewport_width(int available_width) const override;
  bool get_scrollable_tracks_viewport_height() const override {
    return false;
  }

protected:
  explicit List(std::shared_ptr<ListModel> model = { });

  virtual void init() override;
  virtual void update_ui() override;
  virtual void add_notify() override;
  virtual void remove_notify() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class ListKeyForwarder;

  void model_changed();
  void selection_changed();
  void on_mouse_pressed(MousePressEvent &e);
  void on_key_pressed(KeyEvent &e);

  int row_height() const;
  int cell_width() const;

  // Asks the enclosing ScrollPane to re-run its layout after the content size
  // changed.
  void notify_window();
};

}
