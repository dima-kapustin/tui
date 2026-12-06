#pragma once

#include <tui++/table/TableModel.h>

#include <cstddef>
#include <utility>
#include <vector>

namespace tui {

// The mutable table model: rows of values. Rows may be ragged; a missing
// value reads as empty, and an edit pads the row up to the written column.
class DefaultTableModel: public TableModel {
  std::vector<std::vector<CellValue>> rows;

  void changed() {
    fire_event<ChangeEvent>(shared_from_this());
  }

public:
  DefaultTableModel() = default;

  explicit DefaultTableModel(std::vector<std::vector<CellValue>> rows) :
      rows(std::move(rows)) {
  }

  size_t get_row_count() const override {
    return this->rows.size();
  }

  CellValue get_value_at(size_t row, size_t column) const override {
    if (row >= this->rows.size() or column >= this->rows[row].size()) {
      return { };
    }
    return this->rows[row][column];
  }

  bool is_cell_editable(size_t row, size_t column) const override {
    (void) column;
    return row < this->rows.size();
  }

  void value_changed(size_t row, size_t column, CellValue value) override {
    if (row >= this->rows.size()) {
      return;
    }
    auto &values = this->rows[row];
    if (column >= values.size()) {
      values.resize(column + 1);
    }
    if (values[column] == value) {
      return;
    }
    values[column] = std::move(value);
    changed();
  }

  void add_row(std::vector<CellValue> values) {
    this->rows.push_back(std::move(values));
    changed();
  }

  void insert_row(size_t index, std::vector<CellValue> values) {
    if (index > this->rows.size()) {
      index = this->rows.size();
    }
    this->rows.insert(this->rows.begin() + index, std::move(values));
    changed();
  }

  void remove_row(size_t index) {
    if (index >= this->rows.size()) {
      return;
    }
    this->rows.erase(this->rows.begin() + index);
    changed();
  }

  void set_rows(std::vector<std::vector<CellValue>> rows) {
    this->rows = std::move(rows);
    changed();
  }
};

}
