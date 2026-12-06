#pragma once

#include <tui++/table/TableCell.h>

#include <memory>
#include <optional>
#include <utility>

namespace tui {

class TableSelectionModel;

struct TableSelectionEvent {
  const std::shared_ptr<TableSelectionModel> source;
  const std::optional<TableCell> old_cell;
  const std::optional<TableCell> new_cell;

  constexpr TableSelectionEvent(std::shared_ptr<TableSelectionModel> source, std::optional<TableCell> old_cell, std::optional<TableCell> new_cell) :
      source(std::move(source)), old_cell(old_cell), new_cell(new_cell) {
  }
};

}
