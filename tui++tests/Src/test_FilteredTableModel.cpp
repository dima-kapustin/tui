// Tests of FilteredTableModel: the predicate and comparator order, the
// view/source row mapping, the identity a Table uses to keep its selection,
// the refresh event and the empty result.

#include <tui++/Frame.h>
#include <tui++/ScrollPane.h>
#include <tui++/Table.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/table/FilteredTableModel.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

std::int64_t number_at(std::shared_ptr<TableModel> const &model, std::size_t row, std::size_t column) {
  auto const *value = model->get_value_at(row, column);
  auto const *number = value ? value->get_if<std::int64_t>() : nullptr;
  return number ? *number : -1;
}

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

}

void test_FilteredTableModel() {
  std::fprintf(stderr, "test_FilteredTableModel: filtering, sorting and selection identity\n");

  auto source = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "d", CellValue(4) },
      { "a", CellValue(1) },
      { "c", CellValue(3) },
      { "b", CellValue(2) },
  });
  auto proxy = std::make_shared<FilteredTableModel>(source);

  auto changes = 0;
  proxy->add_listener([&changes](ChangeEvent &) {
    ++changes;
  });

  // The predicate keeps the even-valued rows; the comparator orders them by
  // their number. View rows map back to the source rows 3, 2, 0.
  proxy->set_filter([source](std::size_t row) {
    return number_at(source, row, 1) % 2 == 0;
  });
  proxy->set_comparator([source](std::size_t left, std::size_t right) {
    return number_at(source, left, 1) < number_at(source, right, 1);
  });
  CHECK(changes >= 2);
  CHECK(proxy->get_row_count() == 2);
  CHECK(proxy->get_source_row(0) == 3);
  CHECK(proxy->get_source_row(1) == 0);
  CHECK(proxy->get_view_row(3) == 0);
  CHECK(proxy->get_view_row(0) == 1);
  CHECK(proxy->get_view_row(1) == FilteredTableModel::NPOS);
  CHECK(proxy->get_row_identity(0) == 3);
  CHECK(number_at(proxy, 0, 1) == 2);
  CHECK(number_at(proxy, 1, 1) == 4);

  // A source edit refreshes the proxy through the source's ChangeEvent; the
  // edited row now enters the view in its new order.
  source->value_changed(1, 1, CellValue(6));
  CHECK(changes >= 3);
  CHECK(proxy->get_row_count() == 3);
  CHECK(proxy->get_view_row(1) == 2);
  CHECK(number_at(proxy, 2, 1) == 6);

  // An empty result has no rows and no values.
  proxy->set_filter([](std::size_t) {
    return false;
  });
  CHECK(proxy->get_row_count() == 0);
  CHECK(proxy->get_value_at(0, 0) == nullptr);
  CHECK(proxy->get_source_row(0) == FilteredTableModel::NPOS);

  // A Table keeps its selected data across a reorder: the row for source row 2
  // ("c") is selected, then a descending comparator moves it, and the
  // selection follows its identity.
  auto frame = make_component<Frame>();
  frame->set_size({ 60, 12 });
  auto pane = make_component<ScrollPane>();
  auto table = make_component<Table>();
  pane->set_viewport_view(table);
  frame->add(pane);
  table->set_model(proxy);
  table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 12, { } },
      { "Number", 8, { } },
  }));
  frame->set_visible(true);
  drain();

  proxy->set_filter([](std::size_t) {
    return true;
  });
  CHECK(proxy->get_row_count() == 4);
  auto c_row = proxy->get_view_row(2);
  CHECK(c_row != FilteredTableModel::NPOS);
  table->select_cell(c_row, 0);
  CHECK(table->get_selection_model()->get_selected_cell()->row == c_row);

  proxy->set_comparator([source](std::size_t left, std::size_t right) {
    return number_at(source, left, 1) > number_at(source, right, 1);
  });
  auto moved = proxy->get_view_row(2);
  CHECK(moved != c_row);
  CHECK(table->get_selection_model()->get_selected_cell().has_value());
  CHECK(table->get_selection_model()->get_selected_cell()->row == moved);

  // Filtering the selected data out drops the selection instead of pointing
  // at whatever row took its place.
  proxy->set_filter([source](std::size_t row) {
    return row != 2;
  });
  CHECK(not table->get_selection_model()->get_selected_cell());

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_FilteredTableModel: ok\n");
}
