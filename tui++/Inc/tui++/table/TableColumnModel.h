#pragma once

#include <tui++/Object.h>
#include <tui++/table/TableColumn.h>

#include <tui++/event/EventSource.h>
#include <tui++/event/TableColumnModelEvent.h>

#include <cstddef>
#include <memory>

namespace tui {

// The table's column model: the displayed columns in their left-to-right
// order. A TableColumn keeps its `model_column` identity across a move, so
// the header's reorder gesture moves the column's data with its title.
class TableColumnModel: public Object, public EventSource<TableColumnModelEvent>, public std::enable_shared_from_this<TableColumnModel> {
public:
  virtual ~TableColumnModel() = default;

  virtual size_t get_column_count() const = 0;
  virtual TableColumn const &get_column(size_t index) const = 0;

  virtual void set_column_width(size_t index, int width) = 0;
  virtual void set_column_auto_width(size_t index, bool auto_width) = 0;
  virtual void set_column_weight(size_t index, double weight) = 0;
  virtual void move_column(size_t from, size_t to) = 0;
};

}
