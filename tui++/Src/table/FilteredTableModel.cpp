#include <tui++/table/FilteredTableModel.h>

#include <algorithm>
#include <utility>

namespace tui {

FilteredTableModel::FilteredTableModel() {
  this->source_listener = [this](ChangeEvent &e) {
    source_changed(e);
  };
}

FilteredTableModel::FilteredTableModel(std::shared_ptr<TableModel> source) :
    FilteredTableModel() {
  // The proxy is not owned yet, so the constructor neither fires nor calls
  // shared_from_this(); it only takes the source and builds the first view.
  this->source = std::move(source);
  if (this->source) {
    this->source->add_listener(this->source_listener);
  }
  build();
}

FilteredTableModel::~FilteredTableModel() {
  if (this->source) {
    this->source->remove_listener(this->source_listener);
  }
}

void FilteredTableModel::set_source(std::shared_ptr<TableModel> const &source) {
  if (this->source) {
    this->source->remove_listener(this->source_listener);
  }
  this->source = source;
  if (this->source) {
    this->source->add_listener(this->source_listener);
  }
  refresh();
}

void FilteredTableModel::set_filter(std::function<bool(std::size_t source_row)> filter) {
  this->filter = std::move(filter);
  refresh();
}

void FilteredTableModel::set_comparator(std::function<bool(std::size_t left_source_row, std::size_t right_source_row)> comparator) {
  this->comparator = std::move(comparator);
  refresh();
}

void FilteredTableModel::refresh() {
  build();
  fire_event<ChangeEvent>(shared_from_this());
}

void FilteredTableModel::build() {
  this->rows.clear();
  this->view_of.assign(this->source ? this->source->get_row_count() : 0, NPOS);
  if (this->source) {
    for (auto row = std::size_t { 0 }; row < this->source->get_row_count(); ++row) {
      if (not this->filter or this->filter(row)) {
        this->rows.push_back(row);
      }
    }
  }
  if (this->comparator) {
    std::stable_sort(this->rows.begin(), this->rows.end(), this->comparator);
  }
  for (auto view = std::size_t { 0 }; view < this->rows.size(); ++view) {
    this->view_of[this->rows[view]] = view;
  }
}

void FilteredTableModel::source_changed(ChangeEvent &) {
  refresh();
}

std::size_t FilteredTableModel::get_view_row(std::size_t source_row) const {
  return source_row < this->view_of.size() ? this->view_of[source_row] : NPOS;
}

std::size_t FilteredTableModel::get_source_row(std::size_t view_row) const {
  return view_row < this->rows.size() ? this->rows[view_row] : NPOS;
}

std::size_t FilteredTableModel::get_row_count() const {
  return this->rows.size();
}

CellValue const *FilteredTableModel::get_value_at(std::size_t row, std::size_t column) const {
  auto source_row = get_source_row(row);
  return this->source and source_row != NPOS ? this->source->get_value_at(source_row, column) : nullptr;
}

CellFormat const& FilteredTableModel::get_column_format(std::size_t column) const {
  return this->source ? this->source->get_column_format(column) : default_cell_format();
}

std::string_view FilteredTableModel::get_text_at(std::size_t row, std::size_t column, CellValue const &value, std::string &scratch) const {
  auto source_row = get_source_row(row);
  if (this->source and source_row != NPOS) {
    return this->source->get_text_at(source_row, column, value, scratch);
  }
  get_column_format(column).format_text(value, scratch);
  return scratch;
}

CellValue FilteredTableModel::value_from_text(std::size_t row, std::size_t column, std::string_view text) const {
  auto source_row = get_source_row(row);
  return this->source and source_row != NPOS ? this->source->value_from_text(source_row, column, text)
                                             : get_column_format(column).get_value(text, empty_cell_value());
}

bool FilteredTableModel::is_cell_editable(std::size_t row, std::size_t column) const {
  auto source_row = get_source_row(row);
  return this->source and source_row != NPOS and this->source->is_cell_editable(source_row, column);
}

void FilteredTableModel::value_changed(std::size_t row, std::size_t column, CellValue value) {
  auto source_row = get_source_row(row);
  if (this->source and source_row != NPOS) {
    this->source->value_changed(source_row, column, std::move(value));
  }
}

TableRow FilteredTableModel::get_row_rule(std::size_t row) const {
  auto source_row = get_source_row(row);
  return this->source and source_row != NPOS ? this->source->get_row_rule(source_row) : TableRow { };
}

void FilteredTableModel::set_row_rule(std::size_t row, TableRow rule) {
  auto source_row = get_source_row(row);
  if (this->source and source_row != NPOS) {
    this->source->set_row_rule(source_row, rule);
  }
}

std::size_t FilteredTableModel::get_row_identity(std::size_t row) const {
  return get_source_row(row);
}

}
