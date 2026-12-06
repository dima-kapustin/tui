#pragma once

#include <tui++/CellValue.h>
#include <tui++/table/TableCellEditor.h>

#include <cstddef>
#include <memory>

namespace tui {

class CheckBox;

// Edits a boolean table cell with a check box. A click, Space or Enter toggles
// the box and commits the new boolean immediately; Escape cancels.
class CheckBoxCellEditor: public TableCellEditor {
public:
  CheckBoxCellEditor();
  ~CheckBoxCellEditor() override;

  std::shared_ptr<CheckBox> get_check_box() const;

protected:
  std::shared_ptr<Component> create_component() override;
  void prepare_component(CellValue const &value, std::string const &text) override;
  CellValue get_value() const override;
  Rectangle get_editor_bounds(Table const &table, size_t row, size_t column) const override;

private:
  std::shared_ptr<CheckBox> check_box;
  CellValue current_value;
};

}
