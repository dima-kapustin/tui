#pragma once

#include <tui++/table/TableColumnModel.h>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <utility>
#include <vector>

namespace tui {

class DefaultTableColumnModel: public TableColumnModel {
  std::vector<TableColumn> columns;
  size_t next_model_column = 0;
  inline static const TableColumn empty_column { };

  void fire(TableColumnModelEvent::Id id, size_t index = 0, size_t from = 0, size_t to = 0) {
    fire_event<TableColumnModelEvent>(shared_from_this(), id, index, from, to);
  }

  bool model_column_used(size_t identity) const {
    return std::ranges::any_of(this->columns, [identity](TableColumn const &column) {
      return column.model_column == identity;
    });
  }

  void assign_model_column(TableColumn &column) {
    if (column.model_column != TableColumn::UNASSIGNED_MODEL_COLUMN) {
      return;
    }
    while (model_column_used(this->next_model_column)) {
      ++this->next_model_column;
    }
    column.model_column = this->next_model_column++;
  }

  void assign_model_columns() {
    for (auto &column : this->columns) {
      assign_model_column(column);
    }
  }

public:
  DefaultTableColumnModel() = default;

  explicit DefaultTableColumnModel(std::vector<TableColumn> columns) :
      columns(std::move(columns)) {
    assign_model_columns();
  }

  DefaultTableColumnModel(std::initializer_list<TableColumn> columns) :
      columns(columns) {
    assign_model_columns();
  }

  size_t get_column_count() const override {
    return this->columns.size();
  }

  TableColumn const &get_column(size_t index) const override {
    return index < this->columns.size() ? this->columns[index] : empty_column;
  }

  // Zero restores the title-derived width; any positive width is explicit.
  void set_column_width(size_t index, int width) override {
    if (index >= this->columns.size()) {
      return;
    }
    width = std::max(0, width);
    if (this->columns[index].width == width) {
      return;
    }
    this->columns[index].width = width;
    fire(TableColumnModelEvent::COLUMN_CHANGED, index);
  }

  // The width comes from the title and the cells; `width` is ignored.
  void set_column_auto_width(size_t index, bool auto_width) override {
    if (index >= this->columns.size() or this->columns[index].auto_width == auto_width) {
      return;
    }
    this->columns[index].auto_width = auto_width;
    fire(TableColumnModelEvent::COLUMN_CHANGED, index);
  }

  // Zero returns the column to its fixed or content sizing; a negative
  // weight is zero too.
  void set_column_weight(size_t index, double weight) override {
    if (index >= this->columns.size()) {
      return;
    }
    // std::max also folds a NaN to the non-flexible zero.
    weight = std::max(0.0, weight);
    if (this->columns[index].weight == weight) {
      return;
    }
    this->columns[index].weight = weight;
    fire(TableColumnModelEvent::COLUMN_CHANGED, index);
  }

  // Caps an auto-width column's content in character cells; zero is unlimited.
  void set_column_max_width(size_t index, int max_width) {
    if (index >= this->columns.size()) {
      return;
    }
    max_width = std::max(0, max_width);
    if (this->columns[index].max_width == max_width) {
      return;
    }
    this->columns[index].max_width = max_width;
    fire(TableColumnModelEvent::COLUMN_CHANGED, index);
  }

  void set_column_wrap(size_t index, bool wrap) {
    if (index >= this->columns.size() or this->columns[index].wrap == wrap) {
      return;
    }
    this->columns[index].wrap = wrap;
    fire(TableColumnModelEvent::COLUMN_CHANGED, index);
  }

  // The move is one erase and one insert; both endpoints must be displayed
  // columns. The column's model identity travels with it.
  void move_column(size_t from, size_t to) override {
    if (from >= this->columns.size() or to >= this->columns.size() or from == to) {
      return;
    }
    auto column = std::move(this->columns[from]);
    this->columns.erase(this->columns.begin() + from);
    this->columns.insert(this->columns.begin() + to, std::move(column));
    fire(TableColumnModelEvent::COLUMN_MOVED, 0, from, to);
  }

  void add_column(TableColumn column) {
    insert_column(this->columns.size(), std::move(column));
  }

  void insert_column(size_t index, TableColumn column) {
    if (index > this->columns.size()) {
      index = this->columns.size();
    }
    assign_model_column(column);
    this->columns.insert(this->columns.begin() + index, std::move(column));
    fire(TableColumnModelEvent::COLUMN_INSERTED, index);
  }

  void remove_column(size_t index) {
    if (index >= this->columns.size()) {
      return;
    }
    this->columns.erase(this->columns.begin() + index);
    fire(TableColumnModelEvent::COLUMN_REMOVED, index);
  }

  void set_column_title(size_t index, std::string title) {
    if (index >= this->columns.size() or this->columns[index].title == title) {
      return;
    }
    this->columns[index].title = std::move(title);
    fire(TableColumnModelEvent::COLUMN_CHANGED, index);
  }

  void set_column_renderer(size_t index, std::shared_ptr<TableCellRenderer> renderer) {
    if (index >= this->columns.size()) {
      return;
    }
    this->columns[index].renderer = std::move(renderer);
    fire(TableColumnModelEvent::COLUMN_CHANGED, index);
  }
};

}
