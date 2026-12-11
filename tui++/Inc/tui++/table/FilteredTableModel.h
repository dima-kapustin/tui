#pragma once

// FilteredTableModel - a TableModel over another model with a row predicate
// and a comparator. The view rows address this proxy; get_source_row maps a
// view row back and get_view_row maps a source row into the view (NPOS when
// the filter hides it). get_row_identity is the source row, so a Table keeps
// its selection on the same data when the filter or the order changes.
//
// The proxy refreshes when the source fires ChangeEvent, and fires its own
// ChangeEvent after every refresh; set_filter, set_comparator and refresh do
// the same. Values, formats, edits and row rules map through to the source.
// Cell spans are not forwarded: a proxy hides the rows a span would cover.

#include <tui++/table/TableModel.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace tui {

class FilteredTableModel: public TableModel {
public:
  constexpr static std::size_t NPOS = std::size_t(-1);

  FilteredTableModel();

  explicit FilteredTableModel(std::shared_ptr<TableModel> source);

  ~FilteredTableModel() override;

  void set_source(std::shared_ptr<TableModel> const &source);

  std::shared_ptr<TableModel> const& get_source() const {
    return this->source;
  }

  // Whether a source row is visible. An empty predicate keeps every row.
  void set_filter(std::function<bool(std::size_t source_row)> filter);

  // Orders the visible rows by their source rows (negative when left comes
  // first). An empty comparator keeps the source order.
  void set_comparator(std::function<bool(std::size_t left_source_row, std::size_t right_source_row)> comparator);

  // Re-applies the predicate and the comparator and fires the ChangeEvent.
  void refresh();

  // The view row showing `source_row`, or NPOS when the filter hides it.
  std::size_t get_view_row(std::size_t source_row) const;

  // The source row a view row shows, or NPOS past the last view row.
  std::size_t get_source_row(std::size_t view_row) const;

  // ---- TableModel ----

  std::size_t get_row_count() const override;

  CellValue const *get_value_at(std::size_t row, std::size_t column) const override;

  CellFormat const& get_column_format(std::size_t column) const override;

  std::string_view get_text_at(std::size_t row, std::size_t column, CellValue const &value, std::string &scratch) const override;

  CellValue value_from_text(std::size_t row, std::size_t column, std::string_view text) const override;

  bool is_cell_editable(std::size_t row, std::size_t column) const override;

  void value_changed(std::size_t row, std::size_t column, CellValue value) override;

  TableRow get_row_rule(std::size_t row) const override;

  void set_row_rule(std::size_t row, TableRow rule) override;

  std::size_t get_row_identity(std::size_t row) const override;

private:
  // Rebuilds rows/view_of from the source; the caller fires the event.
  void build();

  void source_changed(ChangeEvent &);

  std::shared_ptr<TableModel> source;
  std::function<bool(std::size_t)> filter;
  std::function<bool(std::size_t, std::size_t)> comparator;
  // view row -> source row, and the inverse (NPOS for a hidden source row).
  std::vector<std::size_t> rows;
  std::vector<std::size_t> view_of;
  ChangeListener source_listener;
};

}
