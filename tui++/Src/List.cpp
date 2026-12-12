#include <tui++/List.h>

#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/ListUI.h>

#include <algorithm>
#include <limits>

namespace tui {

// The framework dispatches keys to windows, not to the focus owner, so the
// list registers a forwarder on its owning window while it is displayable.
// Defined outside the anonymous namespace so the friend declaration in the
// header (tui::ListKeyForwarder) names the same class.
class ListKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<List> list;

public:
  explicit ListKeyForwarder(std::weak_ptr<List> const &list) :
      list(list) {
  }

  virtual void key_pressed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto list = this->list.lock(); list and list->is_focus_owner()) {
        list->on_key_pressed(e);
      }
    }
  }

  virtual void key_typed(KeyEvent &) override {
  }
};

List::List(std::shared_ptr<ListModel> model) :
    model(model ? std::move(model) : std::make_shared<DefaultListModel>()),
    selection_model(std::make_shared<ListSelectionModel>()),
    cell_renderer(std::make_shared<ListCellRenderer>()) {
  set_name("list");
}

std::shared_ptr<laf::ListUI> List::get_ui() const {
  return std::static_pointer_cast<laf::ListUI>(this->ui.value());
}

void List::init() {
  base::init();

  this->model_listener = [this](ChangeEvent &) {
    model_changed();
  };
  this->model->add_listener(this->model_listener);
  this->selection_listener = [this](ChangeEvent &) {
    selection_changed();
  };
  this->selection_model->add_listener(this->selection_listener);
  add_listener([this](MousePressEvent &e) {
    on_mouse_pressed(e);
  });

  refresh_view_size();
}

void List::update_ui() {
  base::update_ui();
  refresh_view_size();
}

void List::add_notify() {
  if (auto window = get_containing_window()) {
    this->key_forwarder = std::make_shared<ListKeyForwarder>(std::static_pointer_cast<List>(shared_from_this()));
    window->add_listener(this->key_forwarder);
  }
  base::add_notify();
}

void List::remove_notify() {
  if (auto window = get_containing_window(); window and this->key_forwarder) {
    window->remove_listener(this->key_forwarder);
  }
  this->key_forwarder.reset();
  base::remove_notify();
}

std::shared_ptr<laf::ComponentUI> List::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

// ---- model ----

void List::set_model(std::shared_ptr<ListModel> const &model) {
  auto next = model ? model : std::make_shared<DefaultListModel>();
  if (this->model == next) {
    return;
  }
  if (this->model and this->model_listener) {
    this->model->remove_listener(this->model_listener);
  }
  this->model = next;
  if (this->model_listener) {
    this->model->add_listener(this->model_listener);
  }
  this->selection_model->retain_selection_below(this->model->get_size());
  refresh_view_size();
  repaint();
}

void List::set_selection_model(std::shared_ptr<ListSelectionModel> const &model) {
  if (this->selection_model == model) {
    return;
  }
  if (this->selection_model and this->selection_listener) {
    this->selection_model->remove_listener(this->selection_listener);
  }
  this->selection_model = model ? model : std::make_shared<ListSelectionModel>();
  if (this->selection_listener) {
    this->selection_model->add_listener(this->selection_listener);
  }
  this->selection_model->retain_selection_below(get_item_count());
  repaint();
}

void List::set_selected_index(std::optional<size_t> index) {
  this->selection_model->set_selected_index(index.value_or(ListSelectionModel::NO_SELECTION));
}

void List::set_cell_renderer(std::shared_ptr<ListCellRenderer> const &renderer) {
  this->cell_renderer = renderer ? renderer : std::make_shared<ListCellRenderer>();
  refresh_view_size();
  repaint();
}

// ---- geometry ----

std::optional<size_t> List::get_index_at(int y) const {
  if (y < 0) {
    return std::nullopt;
  }
  auto index = size_t(y / row_height());
  if (index >= get_item_count()) {
    return std::nullopt;
  }
  return index;
}

std::shared_ptr<Viewport> List::get_viewport() const {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto viewport = std::dynamic_pointer_cast<Viewport>(parent)) {
      return viewport;
    }
  }
  return { };
}

void List::scroll_to_selected() {
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  auto index = this->selection_model->get_lead_selection_index();
  if (index == ListSelectionModel::NO_SELECTION) {
    index = this->selection_model->get_min_selection_index();
  }
  if (index == ListSelectionModel::NO_SELECTION) {
    return;
  }
  auto height = row_height();
  auto row = int(std::min<size_t>(index, size_t(std::numeric_limits<int>::max() / height)));
  // Keep the horizontal position: a selection change scrolls by rows only.
  auto position = viewport->get_view_position();
  viewport->scroll_rect_to_visible({ position.x, row * height, std::max(1, viewport->get_width()), height });
}

void List::refresh_view_size() {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto height = row_height();
  auto margin = laf::LookAndFeel::get<Insets>(this, "List.Margin", Insets { 0, 1, 0, 1 });
  auto count = get_item_count();
  auto width = 0;
  for (auto i = size_t { 0 }; i != count; ++i) {
    auto text = this->model->get_item_at(i);
    width = std::max(width, this->cell_renderer->get_preferred_width(ListCellMeasure { *this, i, text, 0 }));
  }
  width = std::max(1, width + margin.left + margin.right);
  auto rows = std::min<size_t>(count, size_t(std::numeric_limits<int>::max() / height));
  auto content_height = std::max(1, int(rows) * height);
  if (get_preferred_size().width == width and get_preferred_size().height == content_height) {
    return;
  }
  set_preferred_size(Dimension { width, content_height });
  if (auto viewport = get_viewport()) {
    viewport->set_view_size(width, content_height);
    notify_window();
  }
}

Dimension List::get_preferred_scrollable_viewport_size() const {
  // Eight rows is the width-agnostic default a standalone list asks a scroll
  // pane for; the content width keeps a horizontal bar off until one is
  // actually needed.
  return { std::max(1, get_preferred_size().width), 8 * row_height() };
}

int List::get_scrollable_unit_increment(Rectangle const &, Orientation orientation) const {
  return orientation == Orientation::VERTICAL ? row_height() : cell_width();
}

int List::get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const {
  auto length = orientation == Orientation::VERTICAL ? visible_rect.height : visible_rect.width;
  auto unit = orientation == Orientation::VERTICAL ? row_height() : cell_width();
  return std::max(1, length - unit);
}

bool List::get_scrollable_tracks_viewport_width() const {
  // The list fills the viewport while its rows fit; a wider content keeps its
  // natural width, so the pane grows a horizontal bar.
  if (auto viewport = get_viewport()) {
    return get_scrollable_tracks_viewport_width(viewport->get_width());
  }
  return false;
}

bool List::get_scrollable_tracks_viewport_width(int available_width) const {
  // The layout pass's width, not the viewport's current (still zero on the
  // first pass) width: the list fills the viewport from its first paint.
  return get_preferred_size().width <= available_width;
}

// ---- state ----

void List::model_changed() {
  this->selection_model->retain_selection_below(get_item_count());
  refresh_view_size();
  repaint();
}

void List::selection_changed() {
  scroll_to_selected();
  repaint();
}

void List::on_mouse_pressed(MousePressEvent &e) {
  if (e.id == MousePressEvent::MOUSE_RELEASED) {
    auto released = get_index_at(e.y);
    if (released and this->pressed_index == released) {
      fire_event<ActionEvent>(shared_from_this(), ActionKey { }, this->pressed_modifiers);
    }
    this->pressed_index.reset();
    return;
  }
  if (e.id != MousePressEvent::MOUSE_PRESSED or e.button != MousePressEvent::LEFT_BUTTON) {
    return;
  }

  auto index = get_index_at(e.y);
  if (not index) {
    this->selection_model->clear_selection();
    this->pressed_index.reset();
    return;
  }

  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto toggle = bool(e.modifiers & (InputEvent::CTRL_DOWN | InputEvent::META_DOWN));
  if (shift) {
    auto anchor = this->selection_model->get_anchor_selection_index();
    this->selection_model->set_selection_interval(anchor == ListSelectionModel::NO_SELECTION ? *index : anchor, *index);
  } else if (toggle) {
    if (this->selection_model->is_selected_index(*index)) {
      this->selection_model->remove_selection_index(*index);
    } else {
      this->selection_model->add_selection_index(*index);
    }
  } else {
    this->selection_model->set_selected_index(*index);
  }
  this->pressed_index = index;
  this->pressed_modifiers = e.modifiers;
  if (is_focusable()) {
    request_focus(FocusEvent::Cause::ACTIVATION);
  }
  e.consume();
}

void List::on_key_pressed(KeyEvent &e) {
  // Alt chords belong to the window's shortcuts, not to row navigation.
  if (e.modifiers & (InputEvent::ALT_DOWN | InputEvent::META_DOWN)) {
    return;
  }
  auto count = get_item_count();
  if (count == 0) {
    return;
  }
  auto selection = this->selection_model;
  auto lead = selection->get_lead_selection_index();
  auto current = lead == ListSelectionModel::NO_SELECTION ? 0 : lead;
  auto page = size_t(std::max(1, get_height() / row_height()));
  if (auto viewport = get_viewport()) {
    page = size_t(std::max(1, viewport->get_height() / row_height()));
  }
  auto extend = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto target = current;
  switch (e.get_key_code()) {
  case KeyEvent::VK_UP:
    target = lead == ListSelectionModel::NO_SELECTION ? count - 1 : (current > 0 ? current - 1 : 0);
    break;
  case KeyEvent::VK_DOWN:
    target = lead == ListSelectionModel::NO_SELECTION ? 0 : std::min(current + 1, count - 1);
    break;
  case KeyEvent::VK_PAGE_UP:
    target = current > page ? current - page : 0;
    break;
  case KeyEvent::VK_PAGE_DOWN:
    target = std::min(current + page, count - 1);
    break;
  case KeyEvent::VK_HOME:
    target = 0;
    break;
  case KeyEvent::VK_END:
    target = count - 1;
    break;
  case KeyEvent::VK_A:
    if (e.modifiers & InputEvent::CTRL_DOWN) {
      selection->set_selection_interval(0, count - 1);
      e.consume();
    }
    return;
  case KeyEvent::VK_ENTER:
    if (lead != ListSelectionModel::NO_SELECTION) {
      fire_event<ActionEvent>(shared_from_this(), ActionKey { }, e.modifiers);
      e.consume();
    }
    return;
  default:
    return;
  }
  if (extend) {
    auto anchor = selection->get_anchor_selection_index();
    selection->set_selection_interval(anchor == ListSelectionModel::NO_SELECTION ? target : anchor, target);
  } else {
    selection->set_selected_index(target);
  }
  e.consume();
}

int List::row_height() const {
  auto metrics = screen.get_text_metrics();
  return metrics ? std::max(1, metrics->get_line_height()) : 1;
}

int List::cell_width() const {
  auto metrics = screen.get_text_metrics();
  return metrics ? std::max(1, metrics->get_char_width(char32_t('M'))) : 1;
}

void List::notify_window() {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
      pane->revalidate();
      return;
    }
  }
}

}
