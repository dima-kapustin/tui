#include <tui++/table/TableCellEditor.h>

#include <tui++/Component.h>
#include <tui++/Insets.h>
#include <tui++/Table.h>
#include <tui++/TextField.h>
#include <tui++/Window.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>

#include <algorithm>
#include <string>
#include <utility>

namespace tui {

// The component is the focus owner while it edits, so its own key handling
// covers typing and Enter; the window still offers the key to every listener,
// and this one is the editor's Escape: a component with a popup closes it
// first, anything else cancels the edit.
class TableCellEditorKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<TableCellEditor> editor;

public:
  explicit TableCellEditorKeyForwarder(std::weak_ptr<TableCellEditor> const &editor) :
      editor(editor) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed or e.get_key_code() != KeyEvent::VK_ESCAPE) {
      return;
    }
    auto editor = this->editor.lock();
    if (not editor or not editor->is_editing()) {
      return;
    }
    if (not editor->handle_escape()) {
      if (auto table = editor->get_table()) {
        table->stop_editing(false);
      } else {
        editor->stop_editing(false);
      }
    }
    e.consume();
  }

  void key_typed(KeyEvent &) override {
  }
};

TableCellEditor::TableCellEditor() = default;

TableCellEditor::~TableCellEditor() {
  // The table may already be destroyed, so the teardown touches only the
  // component.
  if (this->component) {
    this->component->set_visible(false);
  }
}

void TableCellEditor::start_editing(Table &table, size_t row, size_t column) {
  if (is_editing()) {
    stop_editing(false);
  }
  if (row >= table.get_row_count() or column >= table.get_column_count() or not table.is_cell_editable(row, column)) {
    return;
  }
  auto self = table.weak_from_this().lock();
  if (not self) {
    return;
  }
  // A programmatic edit of a cell below the viewport still has to show it.
  table.scroll_cell_to_visible(row, column);

  this->table = std::static_pointer_cast<Table>(self);
  this->cell = TableCell { row, column };

  if (not this->component) {
    this->component = create_component();
    if (not this->component) {
      this->cell.reset();
      this->table.reset();
      return;
    }
    wire_component();
  }

  // A shared editor can be installed on a second table while its component is
  // still a child of the first; reparent it rather than leaving it behind.
  if (auto parent = this->component->get_parent(); parent and parent.get() != &table) {
    parent->remove(this->component);
  }
  if (not this->component->get_parent()) {
    table.add(this->component);
  }
  this->component->set_visible(true);
  update_bounds();
  auto const &value = table.get_value_at(row, column);
  prepare_component(value, table.get_text_at(row, column, value));
  this->component->request_focus(FocusEvent::Cause::ACTIVATION);
  editor_started();

  if (auto window = table.get_containing_window()) {
    this->key_forwarder = std::make_shared<TableCellEditorKeyForwarder>(weak_from_this());
    window->add_listener(this->key_forwarder);
  }
  // A program can start the editor without going through Table::start_editing;
  // the table still has to own the edit for its commit and focus paths.
  auto self_editor = shared_from_this();
  if (not table.is_editing() or table.get_cell_editor() == self_editor) {
    table.adopt_editor(self_editor);
  }
  // The edited cell's separators are painted unhighlighted from the first frame.
  table.repaint_cell(this->cell);
}

void TableCellEditor::stop_editing(bool commit) {
  stop_editing(commit, true);
}

void TableCellEditor::stop_editing(bool commit, bool restore_focus) {
  if (not this->cell) {
    return;
  }

  auto component = this->component;
  auto value = component ? get_value() : CellValue { };
  auto edited_cell = std::exchange(this->cell, std::nullopt);
  auto table = this->table.lock();
  // The exchange above is what keeps a focus-loss listener fired by the
  // teardown from committing the same edit again.

  if (table) {
    if (auto window = table->get_containing_window(); window and this->key_forwarder) {
      window->remove_listener(this->key_forwarder);
    }
  }
  this->key_forwarder.reset();

  if (component) {
    component->set_visible(false);
    if (table and component->get_parent().get() == table.get()) {
      table->remove(component);
    }
  }

  if (commit and table) {
    table->value_changed(edited_cell->row, edited_cell->column, std::move(value));
  }
  // The edited cell's separators return to their selection face.
  if (table) {
    table->repaint_cell(edited_cell);
  }
  // A commit listener can start a new edit; that edit owns the component and
  // the focus, so the old teardown must not take either back.
  if (this->cell) {
    return;
  }

  // The focus-loss path keeps the focus where another component put it. A
  // commit listener that started a different editor also owns the focus now.
  auto window = table ? table->get_containing_window() : nullptr;
  auto focus_owner = window ? window->get_focus_owner() : nullptr;
  auto is_in_table = [&table](std::shared_ptr<Component> component) {
    for (; component; component = component->get_parent()) {
      if (component == table) {
        return true;
      }
    }
    return false;
  };
  auto focus_taken_elsewhere = window and
      (not window->is_focused() or (focus_owner and not is_in_table(focus_owner)));
  if (table and restore_focus and not table->is_editing() and not focus_taken_elsewhere) {
    table->request_focus(FocusEvent::Cause::ACTIVATION);
  }
  // A listener fired by the focus request can start one too; keep its table.
  if (not this->cell) {
    this->table.reset();
  }
}

void TableCellEditor::commit_edit() {
  if (auto table = this->table.lock()) {
    table->stop_editing(true);
  } else {
    stop_editing(true);
  }
}

bool TableCellEditor::is_editing() const {
  return this->cell.has_value();
}

std::optional<TableCell> TableCellEditor::get_cell() const {
  return this->cell;
}

std::shared_ptr<Table> TableCellEditor::get_table() const {
  return this->table.lock();
}

std::shared_ptr<TextField> TableCellEditor::get_text_field() const {
  return std::dynamic_pointer_cast<TextField>(this->component);
}

unsigned TableCellEditor::get_click_count_to_start() const {
  return this->click_count_to_start;
}

void TableCellEditor::set_click_count_to_start(unsigned count) {
  this->click_count_to_start = count;
}

std::shared_ptr<Component> TableCellEditor::get_component() const {
  return this->component;
}

std::shared_ptr<Component> TableCellEditor::create_component() {
  auto field = make_component<TextField>();
  auto weak_editor = weak_from_this();
  // Enter commits through the field's ActionEvent. The focus-loss commit
  // covers the gestures that move the focus straight to another window (a
  // menu click) without pressing a cell first.
  field->add_listener([weak_editor](ActionEvent &) {
    if (auto editor = weak_editor.lock()) {
      editor->commit_edit();
    }
  });
  return field;
}

void TableCellEditor::wire_component() {
  auto weak_editor = weak_from_this();
  this->component->add_listener(FocusEvent::FOCUS_LOST, [weak_editor](FocusEvent &) {
    if (auto editor = weak_editor.lock(); editor and editor->is_editing() and not editor->is_popup_open()) {
      // The component that took the focus keeps it; taking it back here would
      // undo the menu or dialog click that caused the loss.
      if (auto table = editor->get_table()) {
        table->stop_editing(true, false);
      } else {
        editor->stop_editing(true, false);
      }
    }
  });
}

void TableCellEditor::prepare_component(CellValue const &, std::string_view text) {
  if (auto field = get_text_field()) {
    field->set_text(text);
    field->select_all();
  }
}

CellValue TableCellEditor::get_value() const {
  auto field = get_text_field();
  auto table = this->table.lock();
  if (not field or not table or not this->cell) {
    return { };
  }
  return table->value_from_text(this->cell->row, this->cell->column, field->get_text());
}

void TableCellEditor::editor_started() {
}

bool TableCellEditor::handle_escape() {
  return false;
}

bool TableCellEditor::is_popup_open() const {
  return false;
}

void TableCellEditor::move_to(size_t row, size_t column) {
  if (not this->cell) {
    return;
  }
  auto previous = this->cell;
  this->cell = TableCell { row, column };
  // A row that moved under the pinned header must still be editable; the
  // scroll also keeps the component out of the header band.
  if (auto table = this->table.lock()) {
    table->scroll_cell_to_visible(row, column);
  }
  update_bounds();
  // Both rows' edit faces change: the old row is no longer edited, the new
  // one is. Built-in callers repaint around the move; a direct move does not.
  if (auto table = this->table.lock()) {
    table->repaint_cell(previous);
    table->repaint_cell(this->cell);
  }
}

void TableCellEditor::update_bounds() {
  auto table = this->table.lock();
  if (not table or not this->cell or not this->component) {
    return;
  }
  if (this->cell->row >= table->get_row_count() or this->cell->column >= table->get_column_count()) {
    return;
  }

  // The editor covers the cell's content area but leaves the last character
  // cell to the table: it is the column's delimiter cell, which must stay
  // visible (and unhighlighted) while the cell is edited. The table keeps the
  // edit alive for a press on that cell. The field margin keeps the text at
  // the cell's painted origin.
  auto bounds = table->get_cell_bounds(this->cell->row, this->cell->column);
  bounds.width = std::max(1, bounds.width - table->get_cell_width());
  // A tall row keeps its editor one base line at the row top.
  bounds.height = std::min(bounds.height, table->get_row_height());
  if (this->component->get_bounds() != bounds) {
    this->component->set_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
  }
  if (auto field = get_text_field()) {
    auto left = std::clamp(table->get_cell_text_x(this->cell->row, this->cell->column), 0, bounds.width - 1);
    auto margin = Insets { 0, left, 0, 0 };
    if (auto current = field->get_client_property<Insets>("TextField.Margin"); not current or *current != margin) {
      field->set_client_property("TextField.Margin", margin);
    }
  }
}

}
