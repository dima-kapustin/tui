#include <tui++/Table.h>

#include <tui++/Border.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TableUI.h>
#include <tui++/lookandfeel/Translations.h>

#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/table/TableCellEditor.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <utility>

namespace tui {

// The framework dispatches key events to windows, not to the focus owner, so
// the table registers a forwarder on its owning window while it is displayable.
// It stays in the tui namespace, not a nested one, so the friend declaration
// in the header names this class.
class TableKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<Table> table;

public:
  explicit TableKeyForwarder(std::weak_ptr<Table> const &table) :
      table(table) {
  }

  void key_pressed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto table = this->table.lock(); table and KeyboardFocusManager::single->get_focus_owner() == table) {
        table->on_key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

// Drags are retargeted to the component that received the press, but a
// Component hands them to its screen listeners only (see
// WindowMouseEventDispatcher); the same shape SplitPane and the scroll bars
// use for their gestures. The observer lives while a column edge is dragged.
class TableColumnResizeObserver final: public EventListener<Event>, public std::enable_shared_from_this<TableColumnResizeObserver> {
  std::weak_ptr<Table> table;

public:
  explicit TableColumnResizeObserver(std::weak_ptr<Table> const &table) :
      table(table) {
  }

  void event_dispatched(Event &e) override {
    auto table = this->table.lock();
    if (not table) {
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != table) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &mouse = static_cast<MouseDragEvent &>(e);
      table->drag_column_resize(mouse.x);
      e.consume();
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      table->end_column_resize();
      e.consume();
    }
  }
};

Table::Table() :
    model(std::make_shared<DefaultTableModel>()),
    column_model(std::make_shared<DefaultTableColumnModel>()),
    selection_model(std::make_shared<TableSelectionModel>()),
    cell_renderer(std::make_shared<TableCellRenderer>()),
    cell_editor(std::make_shared<TableCellEditor>()) {
}

Table::~Table() {
  this->model->remove_listener(this->model_listener);
  this->column_model->remove_listener(this->column_model_listener);
  this->selection_model->remove_listener(this->selection_listener);
  if (this->resize_observer) {
    screen.remove_listener(this->resize_observer);
  }
}

void Table::init() {
  base::init();

  this->model->add_listener(this->model_listener);
  this->column_model->add_listener(this->column_model_listener);
  this->selection_model->add_listener(this->selection_listener);

  add_listener(MousePressEvent::MOUSE_PRESSED, [this](MousePressEvent &e) {
    on_mouse_pressed(e);
  });
  add_listener(MouseClickEvent::MOUSE_CLICKED, [this](MouseClickEvent &e) {
    on_mouse_clicked(e);
  });
  // The selection and the header paint their focus state differently while
  // the table owns the focus, so a focus change repaints both bands.
  add_listener({ FocusEvent::FOCUS_GAINED, FocusEvent::FOCUS_LOST }, [this](FocusEvent &) {
    if (not is_focus_owner()) {
      this->header_focused = false;
    }
    repaint();
  });

  rebuild_row_order();
  refresh_content_size();
}

void Table::update_ui() {
  base::update_ui();
  refresh_content_size();
  if (is_editing()) {
    get_cell_editor()->update_bounds();
  }
}

void Table::do_layout() {
  base::do_layout();
  // A flexible axis follows the extent the layout assigned, so a pane resize
  // re-runs the allocation. Only a changed extent fits again: the refresh
  // reports a changed preferred size, not the assignment it is running under.
  auto fit_width = this->flexible_columns and get_width() > 0 and get_width() != this->fitted_width;
  auto fit_height = this->flexible_rows and get_height() > 0 and get_height() != this->fitted_height;
  if (fit_width or fit_height) {
    apply_fit(fit_width ? std::optional<int>(get_width()) : std::nullopt, fit_height ? std::optional<int>(get_height()) : std::nullopt);
  }
  if (is_editing()) {
    get_cell_editor()->update_bounds();
  }
}

void Table::add_notify() {
  if (auto window = get_containing_window()) {
    this->key_forwarder = std::make_shared<TableKeyForwarder>(std::static_pointer_cast<Table>(shared_from_this()));
    window->add_listener(this->key_forwarder);
  }
  if (auto viewport = get_viewport()) {
    this->scroll_viewport = viewport;
    viewport->add_listener(this->viewport_listener);
  }
  base::add_notify();
}

void Table::remove_notify() {
  if (auto viewport = this->scroll_viewport.lock()) {
    viewport->remove_listener(this->viewport_listener);
  }
  this->scroll_viewport.reset();
  if (auto window = get_containing_window(); window and this->key_forwarder) {
    window->remove_listener(this->key_forwarder);
  }
  this->key_forwarder.reset();
  base::remove_notify();
}

std::shared_ptr<laf::ComponentUI> Table::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

// ---- model, columns and selection ------------------------------------------

void Table::set_model(std::shared_ptr<TableModel> model) {
  stop_editing(false);
  this->model->remove_listener(this->model_listener);
  if (model) {
    this->model = std::move(model);
  } else {
    this->model = std::make_shared<DefaultTableModel>();
  }
  this->model->add_listener(this->model_listener);

  // The column model is unchanged; a sort key that was valid stays valid.
  rebuild_row_order();
  // Rebuild before clearing: a selection listener must observe the new rows,
  // not the rows of the model being replaced.
  this->selection_model->clear_selection();
  refresh_content_size();
  repaint();
}

std::shared_ptr<TableModel> Table::get_model() const {
  return this->model;
}

void Table::set_column_model(std::shared_ptr<TableColumnModel> model) {
  stop_editing(false);
  this->column_model->remove_listener(this->column_model_listener);
  if (model) {
    this->column_model = std::move(model);
  } else {
    this->column_model = std::make_shared<DefaultTableColumnModel>();
  }
  this->column_model->add_listener(this->column_model_listener);

  if (this->sort_key and this->sort_key->column >= get_column_count()) {
    this->sort_key.reset();
  }
  if (get_column_count() == 0) {
    this->header_focused = false;
    this->header_column = 0;
  } else if (this->header_column >= get_column_count()) {
    this->header_column = get_column_count() - 1;
  }
  if (auto cell = this->selection_model->get_selected_cell(); cell and cell->column >= get_column_count()) {
    this->selection_model->clear_selection();
  }
  rebuild_row_order();
  refresh_content_size();
  repaint();
}

std::shared_ptr<TableColumnModel> Table::get_column_model() const {
  return this->column_model;
}

void Table::set_selection_model(std::shared_ptr<TableSelectionModel> model) {
  stop_editing(false);
  this->selection_model->remove_listener(this->selection_listener);
  if (model) {
    this->selection_model = std::move(model);
  } else {
    this->selection_model = std::make_shared<TableSelectionModel>();
  }
  this->selection_model->add_listener(this->selection_listener);
  if (auto cell = this->selection_model->get_selected_cell(); cell and (cell->row >= get_row_count() or cell->column >= get_column_count())) {
    this->selection_model->clear_selection();
  }
  repaint();
}

std::shared_ptr<TableSelectionModel> Table::get_selection_model() const {
  return this->selection_model;
}

void Table::set_cell_renderer(std::shared_ptr<TableCellRenderer> renderer) {
  this->cell_renderer = renderer ? std::move(renderer) : std::make_shared<TableCellRenderer>();
  // A renderer supplies the preferred widths and heights of every cell, so a
  // replacement can change auto columns and wrapped row heights.
  refresh_content_size();
  repaint();
}

std::shared_ptr<TableCellRenderer> Table::get_cell_renderer() const {
  return this->cell_renderer;
}

std::shared_ptr<TableCellRenderer> Table::get_cell_renderer(size_t column) const {
  if (column < get_column_count()) {
    if (auto renderer = this->column_model->get_column(column).renderer) {
      return renderer;
    }
  }
  return this->cell_renderer;
}

void Table::set_cell_editor(std::shared_ptr<TableCellEditor> editor) {
  stop_editing(false);
  this->cell_editor = editor ? std::move(editor) : std::make_shared<TableCellEditor>();
}

std::shared_ptr<TableCellEditor> Table::get_cell_editor() const {
  return is_editing() ? this->active_editor : this->cell_editor;
}

std::shared_ptr<TableCellEditor> Table::get_cell_editor(size_t column) const {
  if (column < get_column_count()) {
    if (auto editor = this->column_model->get_column(column).editor) {
      return editor;
    }
  }
  return this->cell_editor;
}

std::optional<TableCell> Table::get_edited_cell() const {
  return is_editing() ? get_cell_editor()->get_cell() : std::nullopt;
}

void Table::start_editing() {
  if (auto cell = this->selection_model->get_selected_cell()) {
    start_editing(cell->row, cell->column);
  }
}

void Table::start_editing(size_t row, size_t column) {
  if (auto anchor = get_span_anchor(row, column)) {
    row = anchor->row;
    column = anchor->column;
  }
  auto editor = get_cell_editor(column);
  if (is_editing() and this->active_editor != editor) {
    stop_editing(false);
  }
  this->active_editor = editor;
  editor->start_editing(*this, row, column);
  // A listener fired by the start can start another edit; that edit owns the
  // active editor, so only this editor's own successful start stays here.
  if (this->active_editor == editor and (not editor->is_editing() or editor->get_table().get() != this)) {
    this->active_editor.reset();
  }
}

void Table::stop_editing(bool commit) {
  stop_editing(commit, true);
}

void Table::stop_editing(bool commit, bool restore_focus) {
  auto editor = std::exchange(this->active_editor, nullptr);
  // A shared editor can have been reparented to another table since it was
  // started here; this table no longer owns its edit.
  if (not editor or editor->get_table().get() != this) {
    return;
  }
  editor->stop_editing(commit, restore_focus);
  // A commit listener can start an edit; that edit owns the new active editor,
  // so only a re-entered same editor is restored here.
  if (editor->is_editing() and editor->get_table().get() == this) {
    this->active_editor = editor;
  }
}

bool Table::is_editing() const {
  return this->active_editor and this->active_editor->get_table().get() == this and this->active_editor->is_editing();
}

void Table::adopt_editor(std::shared_ptr<TableCellEditor> const &editor) {
  if (editor and editor->get_table().get() == this and editor->is_editing()) {
    this->active_editor = editor;
  }
}

size_t Table::get_row_count() const {
  return this->model->get_row_count();
}

size_t Table::get_column_count() const {
  return this->column_model->get_column_count();
}

CellValue const &Table::get_value_at(size_t row, size_t column) const {
  if (row >= get_row_count() or column >= get_column_count()) {
    return empty_cell_value();
  }
  auto const *value = this->model->get_value_at(map_row(row), get_model_column(column));
  return value ? *value : empty_cell_value();
}

std::string_view Table::get_text_at(size_t row, size_t column, CellValue const &value) const {
  if (row >= get_row_count() or column >= get_column_count()) {
    return { };
  }
  return this->model->get_text_at(map_row(row), get_model_column(column), value, this->text_scratch);
}

bool Table::is_cell_editable(size_t row, size_t column) const {
  return row < get_row_count() and column < get_column_count() and this->model->is_cell_editable(map_row(row), get_model_column(column));
}

CellValue Table::value_from_text(size_t row, size_t column, std::string_view text) const {
  if (row < get_row_count() and column < get_column_count()) {
    return this->model->value_from_text(map_row(row), get_model_column(column), text);
  }
  return CellValue(text);
}

void Table::value_changed(size_t row, size_t column, CellValue value) {
  if (row < get_row_count() and column < get_column_count()) {
    this->model->value_changed(map_row(row), get_model_column(column), std::move(value));
  }
}

size_t Table::get_model_column(size_t column) const {
  if (column < get_column_count()) {
    return this->column_model->get_column(column).model_column;
  }
  return column;
}

std::string_view Table::get_column_title(size_t column) const {
  if (column >= get_column_count()) {
    return { };
  }
  return laf::displayed_text(*this, this->column_model->get_column(column).title);
}

size_t Table::map_row(size_t row) const {
  return row < this->row_order.size() ? this->row_order[row] : row;
}

void Table::rebuild_row_order() {
  auto count = this->model->get_row_count();
  this->row_order.resize(count);
  std::iota(this->row_order.begin(), this->row_order.end(), size_t { 0 });

  if (not this->sort_key or this->sort_key->column >= get_column_count()) {
    return;
  }
  auto const key = *this->sort_key;
  auto const model_column = get_model_column(key.column);
  auto const &format = this->model->get_column_format(model_column);
  auto values = std::vector<CellValue const *>(count);
  for (auto row = size_t { 0 }; row != count; ++row) {
    values[row] = this->model->get_value_at(row, model_column);
  }
  std::stable_sort(this->row_order.begin(), this->row_order.end(), [&key, &format, &values](size_t left, size_t right) {
    auto comparison = format.compare(values[left] ? *values[left] : empty_cell_value(), //
        values[right] ? *values[right] : empty_cell_value());
    return key.ascending ? comparison < 0 : comparison > 0;
  });
}

void Table::remap_selection_after_sort(size_t model_row) {
  auto selected = this->selection_model->get_selected_cell();
  if (selected) {
    set_selected_model_row(model_row, selected->column);
  }
}

void Table::set_selected_model_row(size_t model_row, size_t column) {
  if (column >= get_column_count()) {
    this->selection_model->clear_selection();
    return;
  }
  for (auto row = size_t { 0 }; row < this->row_order.size(); ++row) {
    if (this->row_order[row] == model_row) {
      this->selection_model->set_selected_cell(row, column);
      return;
    }
  }
  this->selection_model->clear_selection();
}

// ---- geometry ---------------------------------------------------------------

int Table::get_row_height() const {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_line_height());
  }
  return 1;
}

int Table::get_row_height(size_t row) const {
  return row < this->row_heights.size() ? this->row_heights[row] : get_row_height();
}

int Table::get_row_y(size_t row) const {
  return row < this->row_offsets.size() ? this->row_offsets[row] : this->row_offsets.back();
}

int Table::get_header_height() const {
  if (not this->header_visible or get_column_count() == 0) {
    return 0;
  }
  // A shown horizontal grid line under the header is part of the pinned band:
  // it stays with the header while the rows scroll under it.
  return get_row_height() + get_horizontal_line_height();
}

void Table::set_header_visible(bool visible) {
  if (this->header_visible == visible) {
    return;
  }
  this->header_visible = visible;
  this->header_focused = false;
  refresh_content_size();
  repaint();
}

bool Table::is_header_visible() const {
  return this->header_visible;
}

int Table::get_header_top() const {
  if (auto viewport = get_viewport()) {
    return viewport->get_view_position().y;
  }
  return 0;
}

int Table::get_cell_width() const {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_char_width('M'));
  }
  return 1;
}

int Table::get_cell_padding() const {
  return get_cell_width();
}

int Table::natural_column_width(size_t column, bool measure_cells) const {
  auto const &data = this->column_model->get_column(column);
  auto cell = std::max(1, get_cell_width());
  auto title_width = 0;
  if (auto metrics = screen.get_text_metrics()) {
    title_width = metrics->get_width(get_column_title(column));
  }
  auto width = 0;
  if (data.auto_width) {
    auto content = title_width;
    if (measure_cells) {
      for (auto row = size_t { 0 }; row < get_row_count(); ++row) {
        content = std::max(content, get_cell_preferred_width(row, column));
      }
    }
    if (data.max_width > 0) {
      content = std::min(content, data.max_width * cell);
    }
    width = std::max(3, (content + cell - 1) / cell + 2) * cell;
    // The separator cell sits inside the auto column's right padding; the
    // title-derived width predates it and keeps its old size.
    if (is_vertical_lines_shown() and column + 1 < get_column_count()) {
      width += cell;
    }
  } else if (data.width > 0) {
    width = data.width * cell;
  } else {
    width = std::max(3, (title_width + cell - 1) / cell + 2) * cell;
  }
  return width;
}

int Table::get_column_width(size_t column) const {
  if (column >= get_column_count()) {
    return 0;
  }
  // Before the first refresh, and while a new column has no cache entry yet,
  // the title-derived width is available without measuring any cell.
  return column < this->column_widths.size() ? this->column_widths[column] : natural_column_width(column, false);
}

int Table::get_cell_preferred_width(size_t row, size_t column) const {
  if (row >= get_row_count() or column >= get_column_count() or is_cell_covered(row, column)) {
    return 0;
  }
  auto const &value = get_value_at(row, column);
  auto text = get_text_at(row, column, value);
  auto measure = TableCellMeasure { *this, row, column, value, text, get_cell_text_width(row, column) };
  // The text starts at get_cell_text_x; TreeTable indents it, so the column
  // covers the origin offset as well as the renderer's content.
  return std::max(0, get_cell_renderer(column)->get_preferred_width(measure) + get_cell_text_x(row, column) - get_cell_padding());
}

int Table::get_cell_text_width(size_t row, size_t column) const {
  if (row >= get_row_count() or column >= get_column_count()) {
    return 1;
  }
  auto span = get_cell_span(row, column);
  auto width = get_column_x(span.column + span.columns) - get_column_x(span.column) - get_cell_text_x(span.row, span.column) - get_cell_padding();
  if (is_vertical_lines_shown() and span.column + span.columns < get_column_count()) {
    width -= get_cell_width();
  }
  return std::max(1, width);
}

bool Table::is_cell_wrapped(size_t column) const {
  return column < get_column_count() and this->column_model->get_column(column).wrap;
}

bool Table::is_vertical_lines_shown() const {
  return laf::LookAndFeel::get<bool>(this, "Table.ShowVerticalLines", true);
}

bool Table::is_horizontal_lines_shown() const {
  return laf::LookAndFeel::get<bool>(this, "Table.ShowHorizontalLines", false);
}

int Table::get_horizontal_line_height() const {
  if (not is_horizontal_lines_shown()) {
    return 0;
  }
  auto border = laf::LookAndFeel::get_border(this, "Table.Grid.Horizontal");
  return border ? std::max(0, border->get_border_insets(*this).top) : 0;
}

void Table::fit_to_width(int available_width) {
  apply_fit(std::max(0, available_width), std::nullopt);
}

void Table::fit_to_height(int available_height) {
  apply_fit(std::nullopt, std::max(0, available_height));
}

void Table::apply_fit(std::optional<int> width, std::optional<int> height) {
  auto changed = (width and *width != this->fitted_width) or (height and *height != this->fitted_height);
  if (not changed) {
    return;
  }
  if (width) {
    this->fitted_width = *width;
  }
  if (height) {
    this->fitted_height = *height;
  }
  refresh_content_size();
  repaint();
}

void Table::resize_column(size_t column, int delta_cells) {
  if (column >= get_column_count() or delta_cells == 0) {
    return;
  }
  auto model = get_column_model();
  auto const data = model->get_column(column);
  auto cell = std::max(1, get_cell_width());
  auto effective = get_column_width(column);
  // Pinning sets the column's own size and drops the rules that would win
  // over it: auto_width measures the cells, and a weight shares the fit.
  auto pin = [&](int wanted) {
    auto cells = std::max(1, (std::max(cell, wanted) + cell - 1) / cell);
    if (data.auto_width) {
      model->set_column_auto_width(column, false);
    }
    if (data.weight != 0) {
      model->set_column_weight(column, 0);
    }
    model->set_column_width(column, cells);
  };
  if (data.weight <= 0) {
    pin(effective + delta_cells * cell);
    return;
  }

  // A weight moves the column's share only against the other weights. A lone
  // weighted column takes the whole remainder whatever its weight, and an
  // unfitted table has no remainder at all; both pin instead.
  auto other_weight = 0.0;
  auto weighted = 0;
  auto floor_total = 0;
  auto shown_total = 0;
  auto floor = 0;
  for (auto index = size_t { 0 }; index < get_column_count(); ++index) {
    auto const &other = model->get_column(index);
    if (other.weight <= 0) {
      continue;
    }
    ++weighted;
    other_weight += other.weight;
    floor_total += std::max(3, other.width) * cell;
    shown_total += get_column_width(index);
    if (index == column) {
      floor = std::max(3, other.width) * cell;
    }
  }
  other_weight -= data.weight;
  auto wanted = std::max(floor, effective + delta_cells * cell);
  if (wanted == effective) {
    // Already at the floor: a weighted column has nowhere left to shrink.
    return;
  }
  auto pool = shown_total - floor_total;
  auto offset = wanted - floor;
  auto denominator = pool - offset;
  auto shifted = denominator > 0 ? double(offset) * other_weight / denominator : 0.0;
  if (this->fitted_width <= 0 or weighted <= 1 or denominator <= 0 or shifted <= 0) {
    pin(wanted);
    return;
  }
  model->set_column_weight(column, shifted);
}

void Table::resize_row(size_t row, int delta_cells) {
  if (row >= get_row_count() or delta_cells == 0) {
    return;
  }
  auto model_row = map_row(row);
  auto rule = this->model->get_row_rule(model_row);
  auto line = get_row_height();
  auto effective = get_row_height(row);
  auto pin = [&](int wanted) {
    rule.height = std::max(1, (std::max(line, wanted) + line - 1) / line);
    rule.weight = 0;
    this->model->set_row_rule(model_row, rule);
  };
  if (rule.weight <= 0) {
    pin(effective + delta_cells * line);
    return;
  }

  auto other_weight = 0.0;
  auto weighted = 0;
  auto floor_total = 0;
  auto shown_total = 0;
  auto floor = 0;
  for (auto display = size_t { 0 }; display < get_row_count(); ++display) {
    auto other = this->model->get_row_rule(map_row(display));
    if (other.weight <= 0) {
      continue;
    }
    ++weighted;
    other_weight += other.weight;
    floor_total += std::max(1, other.height) * line;
    shown_total += get_row_height(display);
    if (display == row) {
      floor = std::max(1, other.height) * line;
    }
  }
  other_weight -= rule.weight;
  auto wanted = std::max(floor, effective + delta_cells * line);
  if (wanted == effective) {
    return;
  }
  auto pool = shown_total - floor_total;
  auto offset = wanted - floor;
  auto denominator = pool - offset;
  auto shifted = denominator > 0 ? double(offset) * other_weight / denominator : 0.0;
  if (this->fitted_height <= 0 or weighted <= 1 or denominator <= 0 or shifted <= 0) {
    pin(wanted);
    return;
  }
  rule.weight = shifted;
  this->model->set_row_rule(model_row, rule);
}

int Table::get_column_x(size_t column) const {
  auto x = 0;
  auto count = std::min(column, get_column_count());
  for (auto index = size_t { 0 }; index < count; ++index) {
    x += get_column_width(index);
  }
  return x;
}

int Table::get_total_width() const {
  auto width = 0;
  for (auto column = size_t { 0 }; column < get_column_count(); ++column) {
    width += get_column_width(column);
  }
  return width;
}

int Table::get_column_at(int x) const {
  if (x < 0) {
    return -1;
  }
  auto left = 0;
  for (auto column = size_t { 0 }; column < get_column_count(); ++column) {
    auto width = get_column_width(column);
    if (x >= left and x < left + width) {
      return int(column);
    }
    left += width;
  }
  return -1;
}

int Table::get_row_at(int y) const {
  if (y < get_header_height() or y >= this->row_offsets.back()) {
    return -1;
  }
  auto next = std::upper_bound(this->row_offsets.begin(), this->row_offsets.end(), y);
  auto row = size_t(next - this->row_offsets.begin()) - 1;
  return row < get_row_count() ? int(row) : -1;
}

std::optional<TableCell> Table::get_cell_at(int x, int y) const {
  // While the table is scrolled, the pinned header covers the top band; a
  // press there is a header press, not a press on the row painted under it.
  if (is_header_at(y)) {
    return { };
  }
  auto row = get_row_at(y);
  auto column = get_column_at(x);
  if (row < 0 or column < 0) {
    return { };
  }
  // A point inside a block belongs to its anchor, whichever covered cell the
  // raw row/column names.
  if (auto anchor = get_span_anchor(size_t(row), size_t(column))) {
    return anchor;
  }
  return TableCell { size_t(row), size_t(column) };
}

Rectangle Table::get_header_bounds() const {
  return { 0, get_header_top(), get_width(), get_header_height() };
}

Rectangle Table::get_header_cell_bounds(size_t column) const {
  if (column >= get_column_count()) {
    return { };
  }
  return { get_column_x(column), get_header_top(), get_column_width(column), get_header_height() };
}

Rectangle Table::get_row_bounds(size_t row) const {
  if (row >= get_row_count()) {
    return { };
  }
  return { 0, get_row_y(row), get_width(), get_row_height(row) };
}

Rectangle Table::get_cell_bounds(size_t row, size_t column) const {
  if (row >= get_row_count() or column >= get_column_count()) {
    return { };
  }
  auto span = get_cell_span(row, column);
  if (span.is_multi_cell() and (span.row != row or span.column != column)) {
    // A covered cell has no face of its own; the anchor paints the block.
    return { };
  }
  auto first_row = span.row;
  auto first_column = span.column;
  auto last_row = first_row + span.rows - 1;
  auto last_column = first_column + span.columns - 1;
  auto x = get_column_x(first_column);
  auto y = get_row_y(first_row);
  auto right = get_column_x(last_column) + get_column_width(last_column);
  auto bottom = get_row_y(last_row) + get_row_height(last_row);
  return { x, y, right - x, bottom - y };
}

TableSpan Table::get_cell_span(size_t row, size_t column) const {
  for (auto const &span : this->span_anchors) {
    if (row >= span.row and row < span.row + span.rows and column >= span.column and column < span.column + span.columns) {
      return span;
    }
  }
  return { row, column, 1, 1 };
}

size_t Table::get_span_count() const {
  return this->span_anchors.size();
}

TableSpan Table::get_span_at(size_t index) const {
  return index < this->span_anchors.size() ? this->span_anchors[index] : TableSpan { };
}

std::optional<TableCell> Table::get_span_anchor(size_t row, size_t column) const {
  auto span = get_cell_span(row, column);
  if (not span.is_multi_cell()) {
    return std::nullopt;
  }
  return TableCell { span.row, span.column };
}

bool Table::is_cell_covered(size_t row, size_t column) const {
  auto span = get_cell_span(row, column);
  return span.is_multi_cell() and (span.row != row or span.column != column);
}

int Table::get_cell_text_x(size_t, size_t) const {
  return get_cell_padding();
}

size_t Table::get_declared_span_count() const {
  return this->model->get_cell_span_count();
}

TableSpan Table::get_declared_span_at(size_t index) const {
  return this->model->get_cell_span_at(index);
}

void Table::layout_spans() {
  this->span_anchors.clear();
  auto count = get_declared_span_count();
  auto rows = get_row_count();
  auto columns = get_column_count();
  if (count == 0 or rows == 0 or columns == 0) {
    return;
  }

  // Model row -> displayed row (identity until a sort).
  auto row_display = std::vector<size_t>(rows);
  for (auto display = size_t { 0 }; display < rows; ++display) {
    auto model_row = map_row(display);
    if (model_row < row_display.size()) {
      row_display[model_row] = display;
    }
  }
  // Model column identity -> displayed column. An identity can be missing
  // when its column is not part of the column model.
  auto column_display = std::map<size_t, size_t> { };
  for (auto display = size_t { 0 }; display < columns; ++display) {
    column_display.emplace(get_model_column(display), display);
  }

  for (auto index = size_t { 0 }; index < count; ++index) {
    auto span = get_declared_span_at(index);
    if (not span.is_multi_cell() or span.row >= rows) {
      continue;
    }
    auto found = column_display.find(span.column);
    if (found == column_display.end()) {
      // An anchor whose column is not shown cannot paint a block.
      continue;
    }
    auto anchor_row = row_display[span.row];
    auto anchor_column = found->second;
    // The block survives only where the covered rows/columns are next to the
    // anchor in display order; a sort or a column move can cut it short.
    auto display_rows = size_t { 1 };
    for (auto display = anchor_row + 1; display < rows; ++display) {
      auto model_row = map_row(display);
      if (model_row < span.row or model_row >= span.row + span.rows) {
        break;
      }
      ++display_rows;
    }
    auto display_columns = size_t { 1 };
    for (auto display = anchor_column + 1; display < columns; ++display) {
      auto model_column = get_model_column(display);
      if (model_column < span.column or model_column >= span.column + span.columns) {
        break;
      }
      ++display_columns;
    }
    if (display_rows == 1 and display_columns == 1) {
      continue;
    }
    auto clamped = TableSpan { anchor_row, anchor_column, display_rows, display_columns, span.horizontal, span.vertical };
    // A custom model can declare overlapping blocks; the first declaration
    // wins and a later one that intersects it is dropped.
    auto overlaps = std::ranges::any_of(this->span_anchors, [&clamped](TableSpan const &accepted) {
      return spans_intersect(accepted, clamped);
    });
    if (not overlaps) {
      this->span_anchors.push_back(clamped);
    }
  }
}

void Table::layout_columns() {
  auto cell = std::max(1, get_cell_width());
  auto columns = get_column_count();
  auto widths = std::vector<int>(columns);
  auto auto_columns = std::vector<size_t> { };
  auto weighted_columns = std::vector<size_t> { };
  auto natural_total = 0;
  auto fixed_total = 0;
  auto floor_total = 0;
  auto total_weight = 0.0;
  for (auto column = size_t { 0 }; column < columns; ++column) {
    widths[column] = natural_column_width(column, true);
    natural_total += widths[column];
    auto const &data = this->column_model->get_column(column);
    if (data.weight > 0) {
      weighted_columns.push_back(column);
      total_weight += data.weight;
      floor_total += std::max(3, data.width) * cell;
    } else {
      fixed_total += widths[column];
      if (data.auto_width) {
        auto_columns.push_back(column);
      }
    }
  }
  this->flexible_columns = not weighted_columns.empty();
  this->minimum_width = fixed_total + floor_total;

  if (this->flexible_columns and this->fitted_width > 0) {
    if (this->fitted_width > this->minimum_width) {
      // The weighted columns share what the fixed and content columns leave;
      // the rounding remainder goes to the largest fractions, so the widths
      // add up to the fitted target.
      auto spare = this->fitted_width - this->minimum_width;
      auto assigned = 0;
      auto fractions = std::vector<std::pair<double, size_t>> { };
      for (auto column : weighted_columns) {
        auto const &data = this->column_model->get_column(column);
        auto share = double(spare) * data.weight / total_weight;
        auto whole = int(share);
        widths[column] = std::max(3, data.width) * cell + whole;
        assigned += whole;
        fractions.emplace_back(share - whole, column);
      }
      std::ranges::sort(fractions, [](auto const &left, auto const &right) {
        return left.first > right.first;
      });
      for (auto index = 0; index < spare - assigned and index < int(fractions.size()); ++index) {
        ++widths[fractions[size_t(index)].second];
      }
    } else {
      // The target cannot hold the floors; the table keeps them and scrolls.
      for (auto column : weighted_columns) {
        widths[column] = std::max(3, this->column_model->get_column(column).width) * cell;
      }
    }
  } else if (not this->flexible_columns and this->fitted_width > 0 and natural_total > this->fitted_width and not auto_columns.empty()) {
    // No flexible column: the shortfall comes out of the auto columns in
    // proportion to their natural widths, each no narrower than three cells.
    auto auto_total = 0;
    for (auto column : auto_columns) {
      auto_total += widths[column];
    }
    auto target = std::max(0, this->fitted_width - (natural_total - auto_total));
    for (auto column : auto_columns) {
      auto share = int(int64_t(widths[column]) * target / auto_total);
      widths[column] = std::max(3 * cell, share);
    }
  }
  this->column_widths = std::move(widths);
}

void Table::layout_rows() {
  auto columns = get_column_count();
  auto rows = get_row_count();
  auto line = get_horizontal_line_height();
  auto header = get_header_height();
  auto unit = get_row_height();
  auto heights = std::vector<int>(rows);
  auto floors = std::vector<int>(rows);
  auto rules = std::vector<TableRow>(rows);
  auto weighted_rows = std::vector<size_t> { };
  auto total_weight = 0.0;
  for (auto row = size_t { 0 }; row < rows; ++row) {
    auto rule = this->model->get_row_rule(map_row(row));
    auto content = unit;
    for (auto column = size_t { 0 }; column < columns; ++column) {
      if (is_cell_covered(row, column)) {
        continue;
      }
      auto const &value = get_value_at(row, column);
      auto text = get_text_at(row, column, value);
      auto measure = TableCellMeasure { *this, row, column, value, text, get_cell_text_width(row, column) };
      content = std::max(content, get_cell_renderer(column)->get_preferred_height(measure));
    }
    rules[row] = rule;
    if (rule.weight > 0) {
      weighted_rows.push_back(row);
      total_weight += rule.weight;
      floors[row] = std::max(1, rule.height) * unit;
      heights[row] = std::max(content, floors[row]);
    } else {
      heights[row] = rule.height > 0 ? std::max(1, rule.height) * unit : content;
    }
  }
  // The anchor row's own content was measured at the merged width, so a
  // multi-row block already covers its text when the anchor is a content row;
  // a fixed or weighted anchor row keeps its size and the block clips.
  auto opaque_total = header + (rows > 0 ? int(rows - 1) * line : 0);
  auto floor_total = 0;
  for (auto row = size_t { 0 }; row < rows; ++row) {
    if (rules[row].weight > 0) {
      floor_total += floors[row];
    } else {
      opaque_total += heights[row];
    }
  }
  this->flexible_rows = not weighted_rows.empty();
  this->minimum_height = opaque_total + floor_total;

  if (this->flexible_rows and this->fitted_height > 0) {
    if (this->fitted_height > this->minimum_height) {
      auto spare = this->fitted_height - this->minimum_height;
      auto assigned = 0;
      auto fractions = std::vector<std::pair<double, size_t>> { };
      for (auto row : weighted_rows) {
        auto share = double(spare) * rules[row].weight / total_weight;
        auto whole = int(share);
        heights[row] = floors[row] + whole;
        assigned += whole;
        fractions.emplace_back(share - whole, row);
      }
      std::ranges::sort(fractions, [](auto const &left, auto const &right) {
        return left.first > right.first;
      });
      for (auto index = 0; index < spare - assigned and index < int(fractions.size()); ++index) {
        ++heights[fractions[size_t(index)].second];
      }
    } else {
      // The target cannot hold the floors; the rows keep them and the table
      // scrolls, as the viewport's minimum-height check decided.
      for (auto row : weighted_rows) {
        heights[row] = floors[row];
      }
    }
  }

  this->row_heights = std::move(heights);
  this->row_offsets.assign(rows + 1, header);
  for (auto row = size_t { 0 }; row < rows; ++row) {
    // The separator between this row and the next one takes room of its own:
    // the row band keeps its height, the offsets leave the line outside it.
    this->row_offsets[row + 1] = this->row_offsets[row] + this->row_heights[row] + (row + 1 < rows ? line : 0);
  }
}

void Table::refresh_content_size() {
  layout_spans();
  auto flexible = this->flexible_columns or this->flexible_rows;
  layout_columns();
  layout_rows();

  auto width = std::max(1, get_total_width());
  auto height = std::max(1, this->row_offsets.back());
  auto size = Dimension { width, height };
  auto changed = size != get_preferred_size();
  // Whether the view fills the pane is an axis decision the size does not
  // carry: a weight added or removed flips it without moving the size. The
  // pane has to re-resolve the view size on that change too.
  auto flexible_changed = flexible != (this->flexible_columns or this->flexible_rows);
  set_preferred_size(size);
  // Grow the viewport's content size immediately so scroll range and clamps
  // are right without waiting for the next layout pass, then ask the pane
  // (when there is one) to re-run its bar-visibility decision. A pass whose
  // size did not change stays silent: a layout may call this and must not
  // revalidate the pane that is running it.
  if (not changed and not flexible_changed) {
    return;
  }
  if (changed) {
    if (auto viewport = get_viewport()) {
      viewport->set_view_size(width, height);
    }
  }
  if (flexible_changed) {
    revalidate();
  }
  notify_scroll_pane();
}

void Table::select_cell(size_t row, size_t column) {
  if (row >= get_row_count() or column >= get_column_count()) {
    return;
  }
  if (auto anchor = get_span_anchor(row, column)) {
    row = anchor->row;
    column = anchor->column;
  }
  this->selection_model->set_selected_cell(row, column);
}

void Table::scroll_cell_to_visible(size_t row, size_t column) {
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  if (auto anchor = get_span_anchor(row, column)) {
    row = anchor->row;
    column = anchor->column;
  }
  auto bounds = get_cell_bounds(row, column);
  if (bounds.empty()) {
    return;
  }
  auto previous = std::exchange(this->adjusting_view, true);
  viewport->scroll_rect_to_visible(bounds);
  auto position = viewport->get_view_position();
  auto header = get_header_height();
  // The pinned header covers the top band of the viewport, so a cell the
  // scroll put at the very top would be hidden under it.
  if (header > 0 and bounds.y < position.y + header) {
    viewport->set_view_position(position.x, std::max(0, bounds.y - header));
  }
  this->adjusting_view = previous;
}

bool Table::is_row_selection_enabled() const {
  return this->row_selection;
}

void Table::set_row_selection_enabled(bool enabled) {
  if (this->row_selection == enabled) {
    return;
  }
  this->row_selection = enabled;
  repaint();
}

// ---- header focus, sorting and reordering ----------------------------------

bool Table::is_header_focused() const {
  return this->header_focused;
}

size_t Table::get_header_focused_column() const {
  return this->header_column;
}

void Table::focus_header(size_t column) {
  if (get_header_height() == 0 or get_column_count() == 0) {
    clear_header_focus();
    return;
  }
  if (not request_focus(false, true, FocusEvent::Cause::ACTIVATION)) {
    clear_header_focus();
    return;
  }
  this->header_focused = true;
  this->header_column = std::min(column, get_column_count() - 1);

  if (auto viewport = get_viewport()) {
    // Reveal the focused column horizontally without disturbing the vertical
    // position: the header is pinned, so only x scrolls.
    auto position = viewport->get_view_position();
    auto visible = Rectangle { get_column_x(this->header_column), position.y, get_column_width(this->header_column), 1 };
    viewport->scroll_rect_to_visible(visible);
  }
  repaint();
}

bool Table::has_cell_focus() const {
  return is_focus_owner() and not this->header_focused;
}

void Table::focus_body() {
  if (not this->header_focused) {
    return;
  }
  clear_header_focus();
  if (not this->selection_model->is_selected() and get_row_count() > 0 and get_column_count() > 0) {
    select_cell(0, std::min(this->header_column, get_column_count() - 1));
  }
}

bool Table::is_header_at(int y) const {
  auto height = get_header_height();
  auto top = get_header_top();
  return height > 0 and y >= top and y < top + height;
}

std::optional<size_t> Table::get_resize_column_at(int x) const {
  auto columns = get_column_count();
  if (columns == 0) {
    return std::nullopt;
  }
  // A boundary takes the cell on either side of it, so the separator line the
  // header draws is a target and not only the padding after it.
  auto margin = std::max(1, get_cell_width());
  for (auto column = size_t { 0 }; column < columns; ++column) {
    auto boundary = get_column_x(column) + get_column_width(column);
    if (x >= boundary - margin and x <= boundary + margin) {
      return column;
    }
  }
  return std::nullopt;
}

void Table::begin_column_resize(size_t column, int x) {
  this->resizing_column = column;
  this->resize_start_x = x;
  this->resize_applied_cells = 0;
  this->suppress_header_click = true;
  if (not this->resize_observer) {
    this->resize_observer = std::make_shared<TableColumnResizeObserver>(std::static_pointer_cast<Table>(shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->resize_observer);
  }
}

void Table::drag_column_resize(int x) {
  if (not this->resizing_column) {
    return;
  }
  auto cell = std::max(1, get_cell_width());
  auto cells = int(std::lround(double(x - this->resize_start_x) / cell));
  if (cells == this->resize_applied_cells) {
    return;
  }
  resize_column(*this->resizing_column, cells - this->resize_applied_cells);
  this->resize_applied_cells = cells;
}

void Table::end_column_resize() {
  this->resizing_column.reset();
  if (this->resize_observer) {
    screen.remove_listener(this->resize_observer);
    this->resize_observer.reset();
  }
}

void Table::clear_header_focus() {
  if (not this->header_focused) {
    return;
  }
  this->header_focused = false;
  repaint(get_header_bounds());
  // The selected cell paints its unfocused face now; repaint it even when the
  // selection itself did not change.
  repaint_cell(this->selection_model->get_selected_cell());
}

bool Table::is_sortable() const {
  return true;
}

std::optional<Table::SortKey> Table::get_sort_key() const {
  return this->sort_key;
}

bool Table::is_sort_cycle_including_original_order() const {
  return this->sort_cycle_including_original_order;
}

void Table::set_sort_cycle_including_original_order(bool enabled) {
  this->sort_cycle_including_original_order = enabled;
}

void Table::sort_by_column(size_t column) {
  if (not is_sortable() or column >= get_column_count()) {
    return;
  }
  auto ascending = true;
  if (this->sort_key and this->sort_key->column == column) {
    if (this->sort_cycle_including_original_order and not this->sort_key->ascending) {
      clear_sort();
      return;
    }
    ascending = not this->sort_key->ascending;
  }
  set_sort_key(SortKey { column, ascending });
}

void Table::set_sort_key(std::optional<SortKey> key) {
  if (not is_sortable()) {
    key.reset();
  }
  if (key and key->column >= get_column_count()) {
    key.reset();
  }
  if (key == this->sort_key) {
    return;
  }
  stop_editing(true);

  auto selected = this->selection_model->get_selected_cell();
  auto selected_model_row = selected ? std::optional<size_t>(map_row(selected->row)) : std::nullopt;

  this->sort_key = key;
  rebuild_row_order();

  if (selected and selected_model_row) {
    remap_selection_after_sort(*selected_model_row);
  }
  refresh_content_size();
  repaint();
}

void Table::clear_sort() {
  set_sort_key(std::nullopt);
}

void Table::move_column(size_t from, size_t to) {
  auto count = get_column_count();
  if (from >= count or to >= count or from == to) {
    return;
  }
  // Committing before the model reorders is what keeps the edit on the column
  // it was started on; the move event then sees no edit in flight.
  stop_editing(true);
  this->column_model->move_column(from, to);
}

size_t Table::mapped_column(size_t column, size_t from, size_t to) {
  if (column == from) {
    return to;
  }
  if (from < column and column <= to) {
    return column - 1;
  }
  if (to <= column and column < from) {
    return column + 1;
  }
  return column;
}

// ---- listeners --------------------------------------------------------------

std::optional<size_t> Table::find_model_row_by_identity(size_t identity) const {
  if (not this->model) {
    return std::nullopt;
  }
  for (auto row = size_t { 0 }; row < this->model->get_row_count(); ++row) {
    if (this->model->get_row_identity(row) == identity) {
      return row;
    }
  }
  return std::nullopt;
}

void Table::model_changed(ChangeEvent &) {
  // A row has no identity in the model: an insertion above the edited row
  // would leave the field over different data, so any model change cancels
  // the edit. TreeTable overrides this and follows its edited node instead.
  if (is_editing()) {
    stop_editing(false);
  }

  auto selected = this->selection_model->get_selected_cell();
  auto selected_identity = this->selected_row_identity;
  auto selected_model_row = std::optional<std::size_t> { };
  if (selected and selected->row < this->row_order.size()) {
    selected_model_row = this->row_order[selected->row];
  }

  if (this->sort_key and this->sort_key->column >= get_column_count()) {
    this->sort_key.reset();
  }
  rebuild_row_order();
  // The scroll range must cover the new rows before the selection is revealed
  // again; the viewport clamps the scroll against its content size.
  refresh_content_size();

  if (selected) {
    if (selected->column >= get_column_count()) {
      this->selection_model->clear_selection();
    } else if (selected_identity) {
      // A sorted or filtered model may have moved the selected data; find the
      // row that now carries the same identity. A row the change removed from
      // the view takes the selection with it.
      auto model_row = find_model_row_by_identity(*selected_identity);
      if (model_row) {
        set_selected_model_row(*model_row, selected->column);
      } else {
        this->selection_model->clear_selection();
      }
    } else if (selected_model_row) {
      set_selected_model_row(*selected_model_row, selected->column);
    } else if (selected->row >= get_row_count()) {
      this->selection_model->clear_selection();
    }
  }

  repaint();
}

void Table::column_model_changed(TableColumnModelEvent &e) {
  auto selected = this->selection_model->get_selected_cell();
  auto selected_model_row = selected ? get_column_change_model_row(selected->row) : std::nullopt;
  auto selected_column = selected ? selected->column : size_t { 0 };
  auto selection = selected.has_value();

  switch (e.id) {
  case TableColumnModelEvent::COLUMN_MOVED:
    // A move through Table::move_column already committed the edit; a direct
    // model move cannot know which cell it was on, so it cancels.
    if (is_editing()) {
      stop_editing(false);
    }
    column_moved(e.from, e.to);
    if (selection) {
      selected_column = mapped_column(selected_column, e.from, e.to);
    }
    if (this->sort_key) {
      this->sort_key->column = mapped_column(this->sort_key->column, e.from, e.to);
    }
    if (this->header_focused) {
      this->header_column = mapped_column(this->header_column, e.from, e.to);
    }
    break;
  case TableColumnModelEvent::COLUMN_INSERTED:
    if (is_editing()) {
      stop_editing(false);
    }
    column_inserted(e.index);
    if (selection and selected_column >= e.index) {
      ++selected_column;
    }
    if (this->sort_key and this->sort_key->column >= e.index) {
      ++this->sort_key->column;
    }
    if (this->header_focused and this->header_column >= e.index) {
      ++this->header_column;
    }
    break;
  case TableColumnModelEvent::COLUMN_REMOVED:
    if (is_editing()) {
      stop_editing(false);
    }
    column_removed(e.index);
    if (get_column_count() == 0) {
      selection = false;
      this->header_focused = false;
      this->header_column = 0;
      this->sort_key.reset();
    } else {
      if (selection) {
        if (selected_column == e.index) {
          selected_column = std::min(e.index, get_column_count() - 1);
        } else if (selected_column > e.index) {
          --selected_column;
        }
      }
      if (this->sort_key) {
        if (this->sort_key->column == e.index) {
          this->sort_key.reset();
        } else if (this->sort_key->column > e.index) {
          --this->sort_key->column;
        }
      }
      if (this->header_focused) {
        if (this->header_column > e.index) {
          --this->header_column;
        }
        if (this->header_column >= get_column_count()) {
          this->header_column = get_column_count() - 1;
        }
      }
    }
    break;
  case TableColumnModelEvent::COLUMN_CHANGED:
    break;
  }

  rebuild_row_order();
  refresh_content_size();

  if (selection and selected_model_row) {
    select_column_change_model_row(*selected_model_row, selected_column);
  } else if (selection) {
    this->selection_model->clear_selection();
  } else if (get_column_count() == 0) {
    this->selection_model->clear_selection();
  }

  if (is_editing()) {
    get_cell_editor()->update_bounds();
  }
  if (this->header_focused) {
    focus_header(this->header_column);
  }
  repaint();
}

void Table::selection_changed(TableSelectionEvent &e) {
  // Remember the selected row's identity while the model its row index refers
  // to is current; a model change then finds the data after the rebuild.
  this->selected_row_identity.reset();
  if (e.new_cell and e.new_cell->row < this->row_order.size() and this->model) {
    this->selected_row_identity = this->model->get_row_identity(this->row_order[e.new_cell->row]);
  }

  // A program that selects a covered cell still selects the block: the anchor
  // owns the face, the edit and the reveal.
  if (e.new_cell) {
    if (auto anchor = get_span_anchor(e.new_cell->row, e.new_cell->column); anchor and *anchor != *e.new_cell) {
      select_cell(anchor->row, anchor->column);
      return;
    }
  }
  // A selection made while the editor is open (a program or a model change)
  // commits the cell being left behind. A cleared selection means the edited
  // cell left the table, so that path cancels instead of writing it back.
  if (is_editing()) {
    auto edited = get_cell_editor()->get_cell();
    if (edited and e.new_cell != edited) {
      stop_editing(e.new_cell.has_value());
    }
  }
  repaint_cell(e.old_cell);
  repaint_cell(e.new_cell);
  if (e.new_cell) {
    scroll_cell_to_visible(e.new_cell->row, e.new_cell->column);
  }
}

void Table::repaint_cell(std::optional<TableCell> const &cell) {
  if (not cell or cell->row >= get_row_count() or cell->column >= get_column_count()) {
    return;
  }
  auto row = cell->row;
  auto column = cell->column;
  if (auto anchor = get_span_anchor(row, column)) {
    row = anchor->row;
    column = anchor->column;
  }
  auto span = get_cell_span(row, column);
  if (span.is_multi_cell()) {
    // A block can extend past the anchor's row band, so it repaints the whole
    // merged face. The row band outside the block changes with a row
    // selection too; skipping it leaves the old selection face behind on the
    // columns the block does not cover.
    auto bounds = get_cell_bounds(row, column);
    if (bounds.empty()) {
      return;
    }
    if (column > 0) {
      bounds.x -= get_cell_width();
      bounds.width += get_cell_width();
    }
    repaint(bounds);
    if (this->row_selection) {
      repaint(get_row_bounds(row));
    }
    return;
  }
  if (this->row_selection) {
    repaint(get_row_bounds(row));
    // A subtree block anchored on this row can extend past the row band; the
    // row's selection face fills the whole block, so the block's last rows
    // must be repainted too or they keep the old selection color.
    for (auto index = size_t { 0 }; index != get_span_count(); ++index) {
      auto span = get_span_at(index);
      if (span.row != row) {
        continue;
      }
      if (auto bounds = get_cell_bounds(span.row, span.column); not bounds.empty()) {
        repaint(bounds);
      }
    }
    return;
  }
  auto bounds = get_cell_bounds(row, column);
  // The cell's left separator is the previous column's rightmost cell, outside
  // the cell's own bounds. A selection change that skips it would leave the
  // old background on the left edge while the right edge updates.
  if (column > 0) {
    bounds.x -= get_cell_width();
    bounds.width += get_cell_width();
  }
  repaint(bounds);
}

// ---- mouse ------------------------------------------------------------------

void Table::on_mouse_pressed(MousePressEvent &e) {
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }

  // A fresh press owns the click that follows it; only a resize press swallows
  // that click.
  this->suppress_header_click = false;
  if (is_header_at(e.y)) {
    // A header press commits the cell being edited before focusing the header.
    if (is_editing()) {
      stop_editing(true);
    }
    if (auto column = get_resize_column_at(e.x)) {
      begin_column_resize(*column, e.x);
      e.consume();
      return;
    }
    request_focus(false, true, FocusEvent::Cause::MOUSE_EVENT);
    auto column = get_column_at(e.x);
    if (column >= 0) {
      focus_header(size_t(column));
      e.consume();
    }
    return;
  }

  auto row = get_row_at(e.y);
  auto column = get_column_at(e.x);
  // The editor leaves the cell's last character cell to the table as its
  // delimiter; a press there still belongs to the edit. Taking it would stop
  // the edit and move the focus to the table. A press anywhere in a block is
  // a press on its anchor.
  if (is_editing() and row >= 0 and column >= 0) {
    auto pressed_row = size_t(row);
    auto pressed_column = size_t(column);
    if (auto anchor = get_span_anchor(pressed_row, pressed_column)) {
      pressed_row = anchor->row;
      pressed_column = anchor->column;
    }
    if (auto edited = get_edited_cell(); edited and edited->row == pressed_row and edited->column == pressed_column) {
      e.consume();
      return;
    }
  }
  // A press elsewhere commits the cell being edited before the press moves
  // the selection.
  if (is_editing()) {
    stop_editing(true);
  }
  request_focus(false, true, FocusEvent::Cause::MOUSE_EVENT);

  if (row >= 0 and column >= 0) {
    clear_header_focus();
    select_cell(size_t(row), size_t(column));
    e.consume();
  }
}

void Table::on_mouse_clicked(MouseClickEvent &e) {
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }

  // The release of a column-edge drag is a resize, never a header sort.
  if (this->suppress_header_click) {
    this->suppress_header_click = false;
    e.consume();
    return;
  }

  if (is_header_at(e.y)) {
    auto column = get_column_at(e.x);
    // One click sorts; a second flips the direction. With the cycle option the
    // terminal's rapid 1, 2, 1 sequence is three sort gestures, the last of
    // which restores the original order.
    auto click_sorts = this->sort_cycle_including_original_order or e.click_count == 1;
    if (column >= 0 and click_sorts and e.click_count >= 1) {
      sort_by_column(size_t(column));
      e.consume();
    }
    return;
  }

  if (auto cell = get_cell_at(e.x, e.y)) {
    auto editor = get_cell_editor(cell->column);
    if (e.click_count < editor->get_click_count_to_start()) {
      return;
    }
    // A click on the edited cell's uncovered delimiter must not restart the
    // edit: the press kept it alive and the field owns the text selection.
    if (auto edited = get_edited_cell(); edited and *edited == *cell) {
      e.consume();
      return;
    }
    start_editing(cell->row, cell->column);
    e.consume();
  }
}

// ---- keyboard ---------------------------------------------------------------

void Table::move_selection(int row_delta, int column_delta) {
  auto rows = int(get_row_count());
  auto columns = int(get_column_count());
  if (rows <= 0 or columns <= 0) {
    return;
  }
  auto selected = this->selection_model->get_selected_cell();
  if (not selected) {
    select_cell(0, 0);
    return;
  }
  // A block is one stop: the arrow and page moves leave it by its extent, and
  // a move into another block lands on that block's anchor.
  auto span = get_cell_span(selected->row, selected->column);
  auto row = int(selected->row) + row_delta;
  auto column = int(selected->column) + column_delta;
  if (row_delta > 0) {
    row = std::max(row, int(span.row + span.rows));
  } else if (row_delta < 0) {
    row = std::min(row, int(span.row) - 1);
  }
  if (column_delta > 0) {
    column = std::max(column, int(span.column + span.columns));
  } else if (column_delta < 0) {
    column = std::min(column, int(span.column) - 1);
  }
  row = std::clamp(row, 0, rows - 1);
  column = std::clamp(column, 0, columns - 1);
  select_cell(size_t(row), size_t(column));
}

void Table::on_key_pressed(KeyEvent &e) {
  // Alt chords belong to the window's shortcuts, not to cell navigation.
  if (e.modifiers & (InputEvent::ALT_DOWN | InputEvent::META_DOWN)) {
    return;
  }
  auto page = std::max(1, this->visible_row_count - 1);
  if (auto viewport = get_viewport()) {
    page = std::max(1, viewport->get_height() / get_row_height() - 1);
  }

  if (this->header_focused) {
    auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
    switch (e.get_key_code()) {
    case KeyEvent::VK_LEFT:
      if (ctrl) {
        if (is_column_reorder_enabled() and this->header_column > 0) {
          move_column(this->header_column, this->header_column - 1);
        }
      } else if (this->header_column > 0) {
        focus_header(this->header_column - 1);
      }
      e.consume();
      return;
    case KeyEvent::VK_RIGHT:
      if (ctrl) {
        if (is_column_reorder_enabled() and this->header_column + 1 < get_column_count()) {
          move_column(this->header_column, this->header_column + 1);
        }
      } else if (this->header_column + 1 < get_column_count()) {
        focus_header(this->header_column + 1);
      }
      e.consume();
      return;
    case KeyEvent::VK_HOME:
      focus_header(0);
      e.consume();
      return;
    case KeyEvent::VK_END:
      if (get_column_count() > 0) {
        focus_header(get_column_count() - 1);
      }
      e.consume();
      return;
    case KeyEvent::VK_ENTER:
    case KeyEvent::VK_SPACE:
      sort_by_column(this->header_column);
      e.consume();
      return;
    case KeyEvent::VK_DOWN:
    case KeyEvent::VK_ESCAPE:
      focus_body();
      e.consume();
      return;
    default:
      return;
    }
  }

  switch (e.get_key_code()) {
  case KeyEvent::VK_UP: {
    auto selected = this->selection_model->get_selected_cell();
    if (not selected) {
      move_selection(1, 0); // first row
    } else if (selected->row == 0) {
      focus_header(selected->column);
    } else {
      move_selection(-1, 0);
    }
    e.consume();
    return;
  }
  case KeyEvent::VK_DOWN:
    move_selection(1, 0);
    e.consume();
    return;
  case KeyEvent::VK_LEFT:
    move_selection(0, -1);
    e.consume();
    return;
  case KeyEvent::VK_RIGHT:
    move_selection(0, 1);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_UP:
    move_selection(-page, 0);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_DOWN:
    move_selection(page, 0);
    e.consume();
    return;
  case KeyEvent::VK_HOME: {
    auto selected = this->selection_model->get_selected_cell();
    select_cell(selected ? selected->row : 0, 0);
    e.consume();
    return;
  }
  case KeyEvent::VK_END: {
    if (get_column_count() == 0 or get_row_count() == 0) {
      e.consume();
      return;
    }
    auto selected = this->selection_model->get_selected_cell();
    select_cell(selected ? selected->row : 0, get_column_count() - 1);
    e.consume();
    return;
  }
  case KeyEvent::VK_F2:
  case KeyEvent::VK_ENTER:
    start_editing();
    e.consume();
    return;
  default:
    return;
  }
}

// ---- Scrollable ------------------------------------------------------------

Dimension Table::get_preferred_scrollable_viewport_size() const {
  auto preferred = get_preferred_size();
  auto rows = std::max(1, std::min(int(get_row_count()), this->visible_row_count));
  auto height = rows < int(this->row_offsets.size()) ? this->row_offsets[size_t(rows)] : preferred.height;
  return { preferred.width, height };
}

int Table::get_scrollable_unit_increment(Rectangle const &, Orientation orientation) const {
  return orientation == Orientation::VERTICAL ? get_row_height() : get_cell_width();
}

int Table::get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const {
  auto extent = orientation == Orientation::VERTICAL ? visible_rect.height : visible_rect.width;
  return std::max(1, extent - get_scrollable_unit_increment(visible_rect, orientation));
}

bool Table::get_scrollable_tracks_viewport_width() const {
  // The table fills the viewport while its columns fit; a wider content keeps
  // its natural width, so the pane grows a horizontal bar.
  if (auto viewport = get_viewport()) {
    return get_scrollable_tracks_viewport_width(viewport->get_width());
  }
  return false;
}

bool Table::get_scrollable_tracks_viewport_width(int available_width) const {
  // A weighted table fills the pane down to the smallest width its fixed
  // columns and weighted floors need; below that it keeps that width and
  // scrolls. With no weighted column the layout pass's width, not the
  // viewport's current (still zero on the first pass) width, decides: the
  // table fills the viewport from its first paint.
  if (this->flexible_columns) {
    return this->minimum_width <= available_width;
  }
  return get_preferred_size().width <= available_width;
}

bool Table::get_scrollable_tracks_viewport_height() const {
  if (auto viewport = get_viewport()) {
    return get_scrollable_tracks_viewport_height(viewport->get_height());
  }
  return false;
}

bool Table::get_scrollable_tracks_viewport_height(int available_height) const {
  // A weighted row fills the pane while its floor set fits; taller content
  // keeps its height and scrolls, as it always has with no row weight.
  return this->flexible_rows and this->minimum_height <= available_height;
}

int Table::get_visible_row_count() const {
  return this->visible_row_count;
}

void Table::set_visible_row_count(int count) {
  count = std::max(0, count);
  if (count == this->visible_row_count) {
    return;
  }
  this->visible_row_count = count;
  notify_scroll_pane();
  revalidate();
}

std::string Table::to_string() const {
  return describe("table");
}

// ---- layout ----------------------------------------------------------------

std::shared_ptr<Viewport> Table::get_viewport() const {
  // Only the viewport that scrolls this table owns its pinned header and
  // content size; a table nested inside the viewport's view must not touch
  // either.
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto viewport = std::dynamic_pointer_cast<Viewport>(parent)) {
      return viewport->get_view().get() == this ? viewport : nullptr;
    }
  }
  return { };
}

void Table::notify_scroll_pane() {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
      pane->revalidate();
      return;
    }
  }
}

void Table::column_moved(size_t, size_t) {
}

void Table::column_inserted(size_t) {
}

void Table::column_removed(size_t) {
}

std::optional<size_t> Table::get_column_change_model_row(size_t row) const {
  return row < this->row_order.size() ? std::optional<size_t>(this->row_order[row]) : std::nullopt;
}

void Table::select_column_change_model_row(size_t model_row, size_t column) {
  set_selected_model_row(model_row, column);
}

// ---- viewport ---------------------------------------------------------------

void Table::viewport_changed(ChangeEvent &) {
  if (this->adjusting_view or not is_editing()) {
    return;
  }
  auto cell = get_cell_editor()->get_cell();
  if (not cell) {
    return;
  }
  auto bounds = get_cell_bounds(cell->row, cell->column);
  // The pinned header is painted last, but the editor is a child and paints
  // after it; an edit scrolled under the header would cover it and keep the
  // header's clicks. Ending the edit is what keeps the overlay inside the
  // cell area.
  if (not bounds.empty() and bounds.y < get_header_top() + get_header_height()) {
    stop_editing(false);
  }
}

}
