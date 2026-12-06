#include <tui++/table/CheckBoxCellEditor.h>

#include <tui++/CheckBox.h>
#include <tui++/Component.h>
#include <tui++/Table.h>

#include <tui++/event/ActionEvent.h>

namespace tui {

CheckBoxCellEditor::CheckBoxCellEditor() = default;

CheckBoxCellEditor::~CheckBoxCellEditor() = default;

std::shared_ptr<CheckBox> CheckBoxCellEditor::get_check_box() const {
  return this->check_box;
}

std::shared_ptr<Component> CheckBoxCellEditor::create_component() {
  auto check_box = make_component<CheckBox>();
  this->check_box = check_box;

  auto weak_editor = weak_from_this();
  // Toggling the box fires the ActionEvent; a boolean cell commits the new
  // state at once instead of waiting for a separate confirm gesture.
  check_box->add_listener([weak_editor](ActionEvent &) {
    if (auto editor = weak_editor.lock()) {
      editor->commit_edit();
    }
  });
  return check_box;
}

void CheckBoxCellEditor::prepare_component(CellValue const &value, std::string const &) {
  this->current_value = value;
  if (this->check_box) {
    auto checked = value.get_if<bool>();
    this->check_box->set_selected(checked and *checked);
  }
}

CellValue CheckBoxCellEditor::get_value() const {
  if (this->check_box) {
    return this->check_box->is_selected();
  }
  return this->current_value;
}

Rectangle CheckBoxCellEditor::get_editor_bounds(Table const &table, size_t row, size_t column) const {
  // The box and its focus ring use the whole cell; the indicator stays at the
  // leading edge.
  return table.get_cell_bounds(row, column);
}

}
