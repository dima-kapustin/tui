#pragma once

#include <cstddef>
#include <memory>
#include <utility>

namespace tui {

class TableColumnModel;

// A structural column change. A width, title or renderer change reports the
// displayed index in `index`; a move reports the displayed from/to (and
// leaves `index` zero) so a table can keep its selection, header focus and
// sort on the same column.
struct TableColumnModelEvent {
  enum Id : unsigned {
    COLUMN_MOVED,
    COLUMN_INSERTED,
    COLUMN_REMOVED,
    COLUMN_CHANGED
  };

  const std::shared_ptr<TableColumnModel> source;
  const Id id;
  const size_t index;
  const size_t from;
  const size_t to;

  constexpr TableColumnModelEvent(std::shared_ptr<TableColumnModel> source, Id id, size_t index = 0, size_t from = 0, size_t to = 0) :
      source(std::move(source)), id(id), index(index), from(from), to(to) {
  }
};

}
