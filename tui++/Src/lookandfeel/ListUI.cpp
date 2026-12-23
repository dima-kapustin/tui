#include <tui++/lookandfeel/ListUI.h>

#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/list/ListCellRenderer.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>

namespace tui::laf {

// The framework dispatches keys to windows, not to the focus owner, so the
// list forwards the keys of its own window while it holds the focus.
class ListUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<List> list;

public:
  explicit KeyForwarder(std::weak_ptr<List> const &list) :
      list(list) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto list = this->list.lock();
    if (not list or not list->is_focus_owner()) {
      return;
    }
    if (auto ui = list->get_ui()) {
      ui->on_key_pressed(e);
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

ListUI::~ListUI() = default;

void ListUI::install_ui(std::shared_ptr<Component> const &c) {
  this->list = static_cast<List*>(c.get());
  // The list paints an opaque face in the theme's list colors; a program can
  // override either with set_background_color / set_foreground_color.
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "List.BackgroundColor", "List.ForegroundColor");
  this->mouse_pressed_listener = forward_to_ui<ListUI>(std::weak_ptr<Component> { c }, &ListUI::mouse_pressed);
  this->list->add_listener(this->mouse_pressed_listener);
  attach_to_window();
}

void ListUI::uninstall_ui(std::shared_ptr<Component> const &) {
  detach_from_window();
  if (this->list) {
    this->list->remove_listener(this->mouse_pressed_listener);
  }
  this->pressed_index.reset();
  this->pressed_modifiers = InputEvent::NO_MODIFIERS;
  this->list = nullptr;
}

void ListUI::attach_to_window() {
  if (not this->list) {
    return;
  }
  auto window = this->list->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<List> { std::static_pointer_cast<List>(this->list->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void ListUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void ListUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &list = static_cast<List const &>(*c);
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto row_height = std::max(1, metrics->get_line_height());
  auto margin = LookAndFeel::get<Insets>(c.get(), "List.Margin", Insets { 0, 1, 0, 1 });
  auto background = c->get_background_color().value_or(Color { 0xC0, 0xC0, 0xC0 });
  auto foreground = c->get_foreground_color().value_or(Color { 0, 0, 0 });
  auto selection_background = LookAndFeel::get<Color>(c.get(), "List.SelectionBackgroundColor", Color { 0, 0, 0x80 });
  auto selection_foreground = LookAndFeel::get<Color>(c.get(), "List.SelectionForegroundColor", Color { 0xFF, 0xFF, 0xFF });

  g.set_background_color(background);
  g.fill_rect(0, 0, c->get_width(), c->get_height());

  auto count = list.get_item_count();
  if (count == 0) {
    return;
  }

  // Only the rows inside the viewport are visible (the view is sized to the
  // whole content); painting them is all a frame needs.
  auto top = size_t { 0 };
  auto visible = size_t(std::max(0, c->get_height()) / row_height);
  if (auto viewport = list.get_viewport()) {
    top = size_t(std::max(0, viewport->get_view_position().y) / row_height);
    visible = size_t((std::max(0, viewport->get_height()) + row_height - 1) / row_height);
  }
  auto bottom = std::min(count, top + visible);

  auto renderer = list.get_cell_renderer();
  auto selection = list.get_selection_model();
  auto width = c->get_width();
  auto text_width = std::max(0, width - margin.left - margin.right);
  for (auto index = top; index != bottom; ++index) {
    auto text = list.get_model()->get_item_at(index);
    auto row_bounds = Rectangle { 0, int(index) * row_height, width, row_height };
    auto selected = selection->is_selected_index(index);
    if (selected) {
      g.set_background_color(selection_background);
      g.fill_rect(row_bounds);
    }

    // The row's own graphics keeps a renderer from painting over a neighbour
    // and puts the row origin at (0, 0).
    auto row_graphics = g.create(row_bounds);
    row_graphics->set_background_color(selected ? selection_background : background);
    row_graphics->set_foreground_color(selected ? selection_foreground : foreground);
    renderer->paint_cell(*row_graphics, ListCellContext { list, { 0, 0, width, row_height }, margin.left, text_width, index, text, selected, c->is_focus_owner() });
  }
}

void ListUI::mouse_pressed(MousePressEvent &e) {
  auto *list = this->list;
  if (not list) {
    return;
  }
  if (e.id == MousePressEvent::MOUSE_RELEASED) {
    auto released = list->get_index_at(e.y);
    if (released and this->pressed_index == released) {
      list->fire_event<ActionEvent>(list->shared_from_this(), ActionKey { }, this->pressed_modifiers);
    }
    this->pressed_index.reset();
    return;
  }
  if (e.id != MousePressEvent::MOUSE_PRESSED or e.button != MousePressEvent::LEFT_BUTTON) {
    return;
  }

  auto index = list->get_index_at(e.y);
  auto selection = list->get_selection_model();
  if (not index) {
    selection->clear_selection();
    this->pressed_index.reset();
    return;
  }

  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto toggle = bool(e.modifiers & (InputEvent::CTRL_DOWN | InputEvent::META_DOWN));
  if (shift) {
    auto anchor = selection->get_anchor_selection_index();
    selection->set_selection_interval(anchor == ListSelectionModel::NO_SELECTION ? *index : anchor, *index);
  } else if (toggle) {
    if (selection->is_selected_index(*index)) {
      selection->remove_selection_index(*index);
    } else {
      selection->add_selection_index(*index);
    }
  } else {
    selection->set_selected_index(*index);
  }
  this->pressed_index = index;
  this->pressed_modifiers = e.modifiers;
  if (list->is_focusable()) {
    list->request_focus(FocusEvent::Cause::ACTIVATION);
  }
  e.consume();
}

void ListUI::on_key_pressed(KeyEvent &e) {
  auto *list = this->list;
  if (not list) {
    return;
  }
  // Alt chords belong to the window's shortcuts, not to row navigation.
  if (e.modifiers & (InputEvent::ALT_DOWN | InputEvent::META_DOWN)) {
    return;
  }
  auto count = list->get_item_count();
  if (count == 0) {
    return;
  }
  auto selection = list->get_selection_model();
  auto lead = selection->get_lead_selection_index();
  auto current = lead == ListSelectionModel::NO_SELECTION ? 0 : lead;
  auto page = size_t(std::max(1, list->get_height() / list->row_height()));
  if (auto viewport = list->get_viewport()) {
    page = size_t(std::max(1, viewport->get_height() / list->row_height()));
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
      list->fire_event<ActionEvent>(list->shared_from_this(), ActionKey { }, e.modifiers);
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

}
