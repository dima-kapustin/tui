#pragma once

#include <tui++/table/TableModel.h>

#include <cstddef>
#include <deque>
#include <utility>
#include <vector>

namespace tui {

// The mutable table model: rows of values. Rows may be ragged; a missing
// value reads as empty, and an edit pads the row up to the written column.
class DefaultTableModel: public TableModel {
  std::vector<std::vector<CellValue>> rows;
  // One rule per row, kept in step with the rows by every structural change,
  // so a rule stays with the row an insert or a remove moved.
  std::vector<TableRow> row_rules;
  // A deque keeps refs to existing formats valid when a later column is set.
  std::deque<CellFormat> formats;

  void changed() {
    fire_event<ChangeEvent>(shared_from_this());
  }

public:
  DefaultTableModel() = default;

  explicit DefaultTableModel(std::vector<std::vector<CellValue>> rows) :
      rows(std::move(rows)) {
    this->row_rules.resize(this->rows.size());
  }

  size_t get_row_count() const override {
    return this->rows.size();
  }

  CellValue const *get_value_at(size_t row, size_t column) const override {
    if (row >= this->rows.size() or column >= this->rows[row].size()) {
      return nullptr;
    }
    return &this->rows[row][column];
  }

  CellFormat const &get_column_format(size_t column) const override {
    return column < this->formats.size() ? this->formats[column] : default_cell_format();
  }

  // A format changes the text, parsing and order of a column, so the views
  // rebuild as they would for a value change.
  void set_column_format(size_t column, CellFormat format) {
    if (column >= this->formats.size()) {
      this->formats.resize(column + 1);
    }
    this->formats[column] = std::move(format);
    changed();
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
    if (get_column_format(column).is_equal(values[column], value)) {
      return;
    }
    values[column] = std::move(value);
    changed();
  }

  TableRow get_row_rule(size_t row) const override {
    return row < this->row_rules.size() ? this->row_rules[row] : TableRow { };
  }

  void set_row_rule(size_t row, TableRow rule) override {
    if (row >= this->rows.size()) {
      return;
    }
    if (row >= this->row_rules.size()) {
      this->row_rules.resize(row + 1);
    }
    if (this->row_rules[row] == rule) {
      return;
    }
    this->row_rules[row] = rule;
    changed();
  }

  void add_row(std::vector<CellValue> values) {
    this->rows.push_back(std::move(values));
    this->row_rules.push_back(TableRow { });
    changed();
  }

  void insert_row(size_t index, std::vector<CellValue> values) {
    if (index > this->rows.size()) {
      index = this->rows.size();
    }
    this->rows.insert(this->rows.begin() + index, std::move(values));
    // The explicit type picks the single-element insert, not the empty range.
    this->row_rules.insert(this->row_rules.begin() + index, TableRow { });
    changed();
  }

  void remove_row(size_t index) {
    if (index >= this->rows.size()) {
      return;
    }
    this->rows.erase(this->rows.begin() + index);
    this->row_rules.erase(this->row_rules.begin() + index);
    changed();
  }

  void set_rows(std::vector<std::vector<CellValue>> rows) {
    this->rows = std::move(rows);
    this->row_rules.assign(this->rows.size(), TableRow { });
    changed();
  }
};

}
