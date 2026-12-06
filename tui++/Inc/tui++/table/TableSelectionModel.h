#pragma once

#include <tui++/Object.h>
#include <tui++/table/TableCell.h>

#include <tui++/event/EventSource.h>
#include <tui++/event/TableSelectionEvent.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>

namespace tui {

// The table's single selected cell. A view with row selection still records
// the cell under the pointer, so listeners see one shape either way.
class TableSelectionModel: public Object, public EventSource<TableSelectionEvent>, public std::enable_shared_from_this<TableSelectionModel> {
  std::optional<TableCell> selected_cell;

public:
  std::optional<TableCell> get_selected_cell() const {
    return this->selected_cell;
  }

  void set_selected_cell(std::optional<TableCell> cell) {
    if (this->selected_cell != cell) {
      auto old_cell = std::exchange(this->selected_cell, cell);
      fire_event<TableSelectionEvent>(std::static_pointer_cast<TableSelectionModel>(shared_from_this()), old_cell, this->selected_cell);
    }
  }

  void set_selected_cell(size_t row, size_t column) {
    set_selected_cell(TableCell { row, column });
  }

  void clear_selection() {
    set_selected_cell(std::nullopt);
  }

  bool is_selected() const {
    return this->selected_cell.has_value();
  }
};

}
