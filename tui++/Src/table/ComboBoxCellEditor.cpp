#include <tui++/table/ComboBoxCellEditor.h>

#include <tui++/ComboBox.h>
#include <tui++/Component.h>

#include <tui++/event/ActionEvent.h>

#include <utility>

namespace tui {

ComboBoxCellEditor::ComboBoxCellEditor(std::vector<Item> items) :
    items(std::move(items)) {
}

ComboBoxCellEditor::~ComboBoxCellEditor() = default;

std::shared_ptr<ComboBox> ComboBoxCellEditor::get_combo_box() const {
  return this->combo;
}

std::shared_ptr<Component> ComboBoxCellEditor::create_component() {
  auto combo = make_component<ComboBox>();
  for (auto const &item : this->items) {
    combo->add_item(item.text);
  }
  this->combo = combo;

  auto weak_editor = std::weak_ptr<ComboBoxCellEditor> {
      std::static_pointer_cast<ComboBoxCellEditor>(shared_from_this()) };
  // A pick or an Enter commit fires the combo's ActionEvent; that is the one
  // gesture that writes the selected item's value back.
  combo->add_listener([weak_editor](ActionEvent &) {
    if (auto editor = weak_editor.lock()) {
      auto index = editor->combo ? editor->combo->get_selected_index() : std::nullopt;
      if (index and editor->pick_handled(*index)) {
        return;
      }
      editor->commit_edit();
    }
  });
  return combo;
}

void ComboBoxCellEditor::prepare_component(CellValue const &value, std::string_view) {
  this->current_value = value;
  if (this->combo) {
    // A type-ahead match left from the previous edit outranks the selection
    // when the dropdown opens, so it must not survive into this cell.
    this->combo->clear_lookup();
    this->combo->set_selected_index(find_item(value));
  }
}

CellValue ComboBoxCellEditor::get_value() const {
  if (this->combo) {
    if (auto index = this->combo->get_selected_index(); index and *index < this->items.size()) {
      return this->items[*index].value;
    }
  }
  return this->current_value;
}

void ComboBoxCellEditor::editor_started() {
  // A table that is not on the screen has no location for the popup; the
  // dropdown opens on the next gesture once the table is shown.
  if (this->combo and this->combo->is_showing()) {
    this->combo->set_popup_visible(true);
  }
}

bool ComboBoxCellEditor::pick_handled(size_t) {
  return false;
}

bool ComboBoxCellEditor::handle_escape() {
  if (this->combo and this->combo->is_popup_visible()) {
    this->combo->set_popup_visible(false);
    return true;
  }
  return false;
}

bool ComboBoxCellEditor::is_popup_open() const {
  return this->combo and this->combo->is_popup_visible();
}

std::optional<size_t> ComboBoxCellEditor::find_item(CellValue const &value) const {
  for (auto index = size_t { 0 }; index < this->items.size(); ++index) {
    if (this->items[index].value == value) {
      return index;
    }
  }
  return std::nullopt;
}

}
