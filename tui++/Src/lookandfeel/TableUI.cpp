#include <tui++/lookandfeel/TableUI.h>

#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/Table.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/table/TableCellEditor.h>

#include <algorithm>
#include <cmath>

namespace tui::laf {

namespace {

// Each listener resolves the delegate through the weakly held table, so an
// event snapshot taken before a UI reinstall still reaches the live UI.
template<typename Event>
std::function<void(Event &)> forward_to_table_ui(std::weak_ptr<Table> weak_table, void (TableUI::*handler)(Event &)) {
  return [weak_table, handler](Event &e) {
    if (auto table = weak_table.lock()) {
      if (auto ui = table->get_ui()) {
        std::invoke(handler, ui.get(), e);
      }
    }
  };
}

}

// The framework dispatches key events to windows, not to the focus owner, so
// the table registers a forwarder on its owning window while it is displayable.
class TableUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<Table> table;

public:
  explicit KeyForwarder(std::weak_ptr<Table> const &table) :
      table(table) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto table = this->table.lock();
    if (not table) {
      return;
    }
    auto owner = KeyboardFocusManager::single->get_focus_owner();
    // While a cell is being edited the editor component or its popup owns the
    // focus, and Escape still belongs to the table's edit policy.
    if (owner == table or table->is_editing()) {
      if (auto ui = table->get_ui()) {
        ui->key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

// Drags are retargeted to the component that received the press, but a
// Component hands them to its screen listeners only (see
// WindowMouseEventDispatcher); the same shape SplitPane and the scroll bars
// use for their gestures. The observer lives while a column edge is dragged.
class TableUI::ColumnResizeObserver final: public EventListener<Event>, public std::enable_shared_from_this<ColumnResizeObserver> {
  std::weak_ptr<Table> table;

public:
  explicit ColumnResizeObserver(std::weak_ptr<Table> const &table) :
      table(table) {
  }

  void event_dispatched(Event &e) override {
    auto table = this->table.lock();
    if (not table) {
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != table) {
      return;
    }
    auto ui = table->get_ui();
    if (not ui) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &mouse = static_cast<MouseDragEvent &>(e);
      ui->drag_column_resize(mouse.x);
      e.consume();
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      ui->end_column_resize();
      e.consume();
    }
  }
};

TableUI::~TableUI() {
  detach_from_window();
  end_column_resize();
  uninstall_editing_observer();
}

void TableUI::install_ui(std::shared_ptr<Component> const &c) {
  this->table = static_cast<Table*>(c.get());
  auto weak_table = std::weak_ptr<Table> { std::static_pointer_cast<Table>(c->shared_from_this()) };
  this->mouse_pressed_listener = forward_to_table_ui<MousePressEvent>(weak_table, &TableUI::mouse_pressed);
  this->mouse_clicked_listener = forward_to_table_ui<MouseClickEvent>(weak_table, &TableUI::mouse_clicked);
  this->focus_listener = forward_to_table_ui<FocusEvent>(weak_table, &TableUI::focus_changed);
  this->editing_focus_listener = forward_to_table_ui<FocusEvent>(weak_table, &TableUI::editing_focus_lost);
  LookAndFeel::install(c.get(), "Opaque", LookAndFeel::get<bool>("Table.Opaque", true));
  LookAndFeel::install_colors(c.get(), "Table.BackgroundColor", "Table.ForegroundColor");
  this->table->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->table->add_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
  this->table->add_listener(this->focus_listener);
  attach_to_window();
  editing_changed();
}

void TableUI::uninstall_ui(std::shared_ptr<Component> const &un) {
  detach_from_window();
  end_column_resize();
  uninstall_editing_observer();
  if (this->table) {
    this->table->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
    this->table->remove_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
    this->table->remove_listener(this->focus_listener);
  }
  this->table = nullptr;
}

void TableUI::attach_to_window() {
  if (not this->table) {
    return;
  }
  auto window = this->table->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<Table> { std::static_pointer_cast<Table>(this->table->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void TableUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void TableUI::editing_changed() {
  auto editor = this->table and this->table->is_editing() ? this->table->get_cell_editor() : std::shared_ptr<TableCellEditor> { };
  auto component = editor ? editor->get_component() : std::shared_ptr<Component> { };
  if (component.get() == this->editing_component.lock().get()) {
    return;
  }
  uninstall_editing_observer();
  if (component) {
    component->add_listener(FocusEvent::FOCUS_LOST, this->editing_focus_listener);
    this->editing_component = component;
  }
}

void TableUI::uninstall_editing_observer() {
  if (auto component = this->editing_component.lock()) {
    component->remove_listener(FocusEvent::FOCUS_LOST, this->editing_focus_listener);
  }
  this->editing_component.reset();
}

// The selection and the header paint their focus state differently while the
// table owns the focus, so a focus change repaints both bands.
void TableUI::focus_changed(FocusEvent &e) {
  if (not this->table) {
    return;
  }
  if (e.id == FocusEvent::FOCUS_LOST and this->table->is_header_focused()) {
    this->table->clear_header_focus();
  }
  this->table->repaint();
}

// A focus loss outside an open dropdown commits the edit (Swing's
// CellEditorRemover) and leaves the focus with the component that took it; an
// open dropdown owns its own dismissal.
void TableUI::editing_focus_lost(FocusEvent &e) {
  if (not this->table or e.id != FocusEvent::FOCUS_LOST or not this->table->is_editing()) {
    return;
  }
  auto editor = this->table->get_cell_editor();
  if (not editor or editor->is_popup_open()) {
    return;
  }
  this->table->stop_editing(true, false);
}

std::optional<size_t> TableUI::get_resize_column_at(int x) const {
  auto columns = this->table->get_column_count();
  if (columns == 0) {
    return std::nullopt;
  }
  // A boundary takes the cell on either side of it, so the separator line the
  // header draws is a target and not only the padding after it.
  auto margin = std::max(1, this->table->get_cell_width());
  for (auto column = size_t { 0 }; column < columns; ++column) {
    auto boundary = this->table->get_column_x(column) + this->table->get_column_width(column);
    if (x >= boundary - margin and x <= boundary + margin) {
      return column;
    }
  }
  return std::nullopt;
}

void TableUI::begin_column_resize(size_t column, int x) {
  this->resizing_column = column;
  this->resize_start_x = x;
  this->resize_applied_cells = 0;
  this->suppress_header_click = true;
  if (not this->resize_observer) {
    this->resize_observer = std::make_shared<ColumnResizeObserver>(std::weak_ptr<Table> { std::static_pointer_cast<Table>(this->table->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->resize_observer);
  }
}

void TableUI::drag_column_resize(int x) {
  if (not this->table or not this->resizing_column) {
    return;
  }
  auto cell = std::max(1, this->table->get_cell_width());
  auto cells = int(std::lround(double(x - this->resize_start_x) / cell));
  if (cells == this->resize_applied_cells) {
    return;
  }
  this->table->resize_column(*this->resizing_column, cells - this->resize_applied_cells);
  this->resize_applied_cells = cells;
}

void TableUI::end_column_resize() {
  this->resizing_column.reset();
  if (this->resize_observer) {
    screen.remove_listener(this->resize_observer);
    this->resize_observer.reset();
  }
}

void TableUI::mouse_pressed(MousePressEvent &e) {
  if (not this->table or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  auto &table = *this->table;

  // A fresh press owns the click that follows it; only a resize press swallows
  // that click.
  this->suppress_header_click = false;
  if (table.is_header_at(e.y)) {
    // A header press commits the cell being edited before focusing the header.
    if (table.is_editing()) {
      table.stop_editing(true);
    }
    if (auto column = get_resize_column_at(e.x)) {
      begin_column_resize(*column, e.x);
      e.consume();
      return;
    }
    table.request_focus(false, true, FocusEvent::Cause::MOUSE_EVENT);
    auto column = table.get_column_at(e.x);
    if (column >= 0) {
      table.focus_header(size_t(column));
      e.consume();
    }
    return;
  }

  auto row = table.get_row_at(e.y);
  auto column = table.get_column_at(e.x);
  // The editor leaves the cell's last character cell to the table as its
  // delimiter; a press there still belongs to the edit. Taking it would stop
  // the edit and move the focus to the table. A press anywhere in a block is
  // a press on its anchor.
  if (table.is_editing() and row >= 0 and column >= 0) {
    auto pressed_row = size_t(row);
    auto pressed_column = size_t(column);
    if (auto anchor = table.get_span_anchor(pressed_row, pressed_column)) {
      pressed_row = anchor->row;
      pressed_column = anchor->column;
    }
    if (auto edited = table.get_edited_cell(); edited and edited->row == pressed_row and edited->column == pressed_column) {
      e.consume();
      return;
    }
  }
  // A press elsewhere commits the cell being edited before the press moves
  // the selection.
  if (table.is_editing()) {
    table.stop_editing(true);
  }
  table.request_focus(false, true, FocusEvent::Cause::MOUSE_EVENT);

  if (row >= 0 and column >= 0) {
    table.clear_header_focus();
    table.select_cell(size_t(row), size_t(column));
    e.consume();
  }
}

void TableUI::mouse_clicked(MouseClickEvent &e) {
  if (not this->table or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  auto &table = *this->table;

  // The release of a column-edge drag is a resize, never a header sort.
  if (this->suppress_header_click) {
    this->suppress_header_click = false;
    e.consume();
    return;
  }

  if (table.is_header_at(e.y)) {
    auto column = table.get_column_at(e.x);
    // One click sorts; a second flips the direction. With the cycle option the
    // terminal's rapid 1, 2, 1 sequence is three sort gestures, the last of
    // which restores the original order.
    auto click_sorts = table.is_sort_cycle_including_original_order() or e.click_count == 1;
    if (column >= 0 and click_sorts and e.click_count >= 1) {
      table.sort_by_column(size_t(column));
      e.consume();
    }
    return;
  }

  if (auto cell = table.get_cell_at(e.x, e.y)) {
    auto editor = table.get_cell_editor(cell->column);
    if (e.click_count < editor->get_click_count_to_start()) {
      return;
    }
    // A click on the edited cell's uncovered delimiter must not restart the
    // edit: the press kept it alive and the field owns the text selection.
    if (auto edited = table.get_edited_cell(); edited and *edited == *cell) {
      e.consume();
      return;
    }
    table.start_editing(cell->row, cell->column);
    e.consume();
  }
}

void TableUI::move_selection(int row_delta, int column_delta) {
  auto &table = *this->table;
  auto rows = int(table.get_row_count());
  auto columns = int(table.get_column_count());
  if (rows <= 0 or columns <= 0) {
    return;
  }
  auto selected = table.get_selection_model()->get_selected_cell();
  if (not selected) {
    table.select_cell(0, 0);
    return;
  }
  // A block is one stop: the arrow and page moves leave it by its extent, and
  // a move into another block lands on that block's anchor.
  auto span = table.get_cell_span(selected->row, selected->column);
  auto row = int(selected->row) + row_delta;
  auto column = int(selected->column) + column_delta;
  if (row_delta > 0) {
    row = std::max(row, int(span.row + span.rows));
  } else if (row_delta < 0) {
    row = std::min(row, int(span.row) - 1);
  }
  if (column_delta > 0) {
    column = std::max(column, int(span.column + span.columns));
  } else if (column_delta < 0) {
    column = std::min(column, int(span.column) - 1);
  }
  row = std::clamp(row, 0, rows - 1);
  column = std::clamp(column, 0, columns - 1);
  table.select_cell(size_t(row), size_t(column));
}

void TableUI::key_pressed(KeyEvent &e) {
  if (not this->table) {
    return;
  }
  auto &table = *this->table;
  if (table.is_editing()) {
    if (e.get_key_code() == KeyEvent::VK_ESCAPE) {
      // Escape closes the editor's dropdown first; the next Escape cancels the
      // edit.
      auto editor = table.get_cell_editor();
      if (editor and editor->is_editing()) {
        if (not editor->handle_escape()) {
          table.stop_editing(false);
        }
        e.consume();
      }
    }
    return;
  }

  // Alt chords belong to the window's shortcuts, not to cell navigation.
  if (e.modifiers & (InputEvent::ALT_DOWN | InputEvent::META_DOWN)) {
    return;
  }
  auto page = std::max(1, table.get_visible_row_count() - 1);
  if (auto viewport = table.get_viewport()) {
    page = std::max(1, viewport->get_height() / table.get_row_height() - 1);
  }

  if (table.is_header_focused()) {
    auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
    auto header_column = table.get_header_focused_column();
    switch (e.get_key_code()) {
    case KeyEvent::VK_LEFT:
      if (ctrl) {
        if (table.is_column_reorder_enabled() and header_column > 0) {
          table.move_column(header_column, header_column - 1);
        }
      } else if (header_column > 0) {
        table.focus_header(header_column - 1);
      }
      e.consume();
      return;
    case KeyEvent::VK_RIGHT:
      if (ctrl) {
        if (table.is_column_reorder_enabled() and header_column + 1 < table.get_column_count()) {
          table.move_column(header_column, header_column + 1);
        }
      } else if (header_column + 1 < table.get_column_count()) {
        table.focus_header(header_column + 1);
      }
      e.consume();
      return;
    case KeyEvent::VK_HOME:
      table.focus_header(0);
      e.consume();
      return;
    case KeyEvent::VK_END:
      if (table.get_column_count() > 0) {
        table.focus_header(table.get_column_count() - 1);
      }
      e.consume();
      return;
    case KeyEvent::VK_ENTER:
    case KeyEvent::VK_SPACE:
      table.sort_by_column(header_column);
      e.consume();
      return;
    case KeyEvent::VK_DOWN:
    case KeyEvent::VK_ESCAPE:
      table.focus_body();
      e.consume();
      return;
    default:
      return;
    }
  }

  switch (e.get_key_code()) {
  case KeyEvent::VK_UP: {
    auto selected = table.get_selection_model()->get_selected_cell();
    if (not selected) {
      move_selection(1, 0); // first row
    } else if (selected->row == 0) {
      table.focus_header(selected->column);
    } else {
      move_selection(-1, 0);
    }
    e.consume();
    return;
  }
  case KeyEvent::VK_DOWN:
    move_selection(1, 0);
    e.consume();
    return;
  case KeyEvent::VK_LEFT:
    move_selection(0, -1);
    e.consume();
    return;
  case KeyEvent::VK_RIGHT:
    move_selection(0, 1);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_UP:
    move_selection(-page, 0);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_DOWN:
    move_selection(page, 0);
    e.consume();
    return;
  case KeyEvent::VK_HOME: {
    auto selected = table.get_selection_model()->get_selected_cell();
    table.select_cell(selected ? selected->row : 0, 0);
    e.consume();
    return;
  }
  case KeyEvent::VK_END: {
    if (table.get_column_count() == 0 or table.get_row_count() == 0) {
      e.consume();
      return;
    }
    auto selected = table.get_selection_model()->get_selected_cell();
    table.select_cell(selected ? selected->row : 0, table.get_column_count() - 1);
    e.consume();
    return;
  }
  case KeyEvent::VK_F2:
  case KeyEvent::VK_ENTER:
    table.start_editing();
    e.consume();
    return;
  default:
    return;
  }
}

}
