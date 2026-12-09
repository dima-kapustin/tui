#pragma once

#include <tui++/CellValue.h>
#include <tui++/table/TableCellEditor.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tui {

class ComboBox;

// Edits a table cell with a combo box: the cell's value selects one item, a
// pick commits the item's typed value, and the dropdown opens with the edit.
// Items pair the text the dropdown shows with the value the model stores, so
// the two can differ (a status word over an integer code, for example).
class ComboBoxCellEditor: public TableCellEditor {
public:
  struct Item {
    std::string text;
    CellValue value;
  };

  explicit ComboBoxCellEditor(std::vector<Item> items);
  ~ComboBoxCellEditor() override;

  std::shared_ptr<ComboBox> get_combo_box() const;

protected:
  std::shared_ptr<Component> create_component() override;
  void prepare_component(CellValue const &value, std::string_view text) override;
  CellValue get_value() const override;
  // Called with the picked item's index before the standard commit. A
  // subclass that returns true handled the pick itself (it opened another
  // editor, for example) and the combo does not commit it.
  virtual bool pick_handled(size_t index);

  void editor_started() override;
  bool handle_escape() override;
  bool is_popup_open() const override;

private:
  std::vector<Item> items;
  std::shared_ptr<ComboBox> combo;
  // The cell's value when the edit started: a pick replaces it, closing the
  // dropdown without a pick keeps it.
  CellValue current_value;

  std::optional<size_t> find_item(CellValue const &value) const;
};

}
