#pragma once

#include <tui++/CellValue.h>
#include <tui++/table/TableCell.h>
#include <tui++/table/TableCellRenderer.h>
#include <tui++/table/TableColumnModel.h>
#include <tui++/table/TableModel.h>
#include <tui++/table/TableSelectionModel.h>
#include <tui++/table/TableSpan.h>

#include <tui++/Component.h>
#include <tui++/Rectangle.h>
#include <tui++/Scrollable.h>

#include <tui++/event/TreeExpansionEvent.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

class TableCellEditor;
class TableColumnResizeObserver;
class TableKeyForwarder;
class Viewport;

// The cells of a TableModel laid out by a TableColumnModel, with a pinned
// column header, a single selected cell and an in-place editor.
//
// The header is painted by the table itself, not by a child component: while
// the table is inside a Viewport it is drawn at the viewport's visible top,
// so every row scrolls under it while the header stays put. Like Tree, the
// table expects to be the viewport's direct view (a ScrollPane's view): the
// pinned offset and the scroll-to-cell geometry are in the view's coordinates.
// The header owns focus, sorting, column reordering and column resizing:
//   - a click focuses the clicked column and sorts it (ascending, then
//     descending; the optional cycle also restores the original order);
//   - Up from the first row focuses the header, Down or Escape returns;
//   - Left/Right move the focused header column, Ctrl+Left/Right reorder it,
//     Enter or Space sorts the focused column;
//   - a drag on a column's right edge resizes it; the press pins a weighted
//     or auto-width column first, as resize_column does.
//
// Table is also the base for TreeTable, which overrides the public cell
// accessors (get_row_count, get_value_at, get_text_at, is_cell_editable,
// value_from_text, value_changed) and the protected interaction hooks.
// TreeExpansionEvent is part of the event base for that subclass; a plain
// Table never fires it.
class Table: public ComponentExtension<Component, TreeExpansionEvent>, public Scrollable {
  using base = ComponentExtension<Component, TreeExpansionEvent>;

public:
  // The current sort order: a display column and its direction.
  struct SortKey {
    size_t column = 0;
    bool ascending = true;

    bool operator==(SortKey const &) const = default;
  };

  ~Table() override;

  void set_model(std::shared_ptr<TableModel> model);
  std::shared_ptr<TableModel> get_model() const;

  void set_column_model(std::shared_ptr<TableColumnModel> model);
  std::shared_ptr<TableColumnModel> get_column_model() const;

  void set_selection_model(std::shared_ptr<TableSelectionModel> model);
  std::shared_ptr<TableSelectionModel> get_selection_model() const;

  void set_cell_renderer(std::shared_ptr<TableCellRenderer> renderer);
  std::shared_ptr<TableCellRenderer> get_cell_renderer() const;

  // The renderer for one column: the column's own renderer, else the table's.
  std::shared_ptr<TableCellRenderer> get_cell_renderer(size_t column) const;

  // The in-place editor; null installs a new default editor. Replacing an
  // editor ends the edit in flight without committing it. A column with its
  // own TableColumn::editor edits with that one instead; the no-argument
  // getter returns the editor of the edit in flight, else the default.
  void set_cell_editor(std::shared_ptr<TableCellEditor> editor);
  std::shared_ptr<TableCellEditor> get_cell_editor() const;
  std::shared_ptr<TableCellEditor> get_cell_editor(size_t column) const;

  // Starts editing the selected cell, or `row`/`column`. A cell outside the
  // table or one the model marks read-only is rejected. F2 and Enter are the
  // keyboard gestures; a double-click is the mouse gesture.
  void start_editing();
  void start_editing(size_t row, size_t column);
  void stop_editing(bool commit);
  // The focus-loss path ends the edit without taking the focus back: the
  // component that took it keeps it.
  void stop_editing(bool commit, bool restore_focus);
  bool is_editing() const;

  // The cell being edited, if any. The look-and-feel paints its separators
  // unhighlighted and the editor leaves the cell's last character cell to them.
  std::optional<TableCell> get_edited_cell() const;

  // ---- cell access (the subclass seams) --------------------------------

  // The value of one cell, the text it shows and the value an edit produces.
  // A displayed row and column map through the sort order and the column
  // model before they reach the model. The value reference points into the
  // model's storage and the text view into that storage or the table's
  // scratch; a model change or the next text fetch invalidates them.
  virtual size_t get_row_count() const;
  size_t get_column_count() const;
  virtual CellValue const &get_value_at(size_t row, size_t column) const;
  virtual std::string_view get_text_at(size_t row, size_t column, CellValue const &value) const;
  virtual bool is_cell_editable(size_t row, size_t column) const;
  virtual CellValue value_from_text(size_t row, size_t column, std::string_view text) const;
  virtual void value_changed(size_t row, size_t column, CellValue value);

  // The model column a displayed column shows. The column model assigns it at
  // construction and keeps it across a reorder, so a display->model lookup
  // uses this rather than the displayed index.
  size_t get_model_column(size_t column) const;

  // The header text drawn for `column`: the column title looked up in the
  // translation bundles unless the table opted out with
  // Messages::TRANSLATABLE_PROPERTY. The view points into the bundle; a
  // bundle change invalidates it.
  std::string_view get_column_title(size_t column) const;

  // ---- geometry --------------------------------------------------------

  // The base line height and one row's height at the current layout.
  int get_row_height() const;
  int get_row_height(size_t row) const;
  // The row's top in the table's coordinates; the header height for row 0.
  int get_row_y(size_t row) const;
  int get_header_height() const;

  // Whether the pinned column header is shown. A hidden header paints nothing
  // and its band belongs to the rows, as Swing's setTableHeader(null) does.
  void set_header_visible(bool visible);
  bool is_header_visible() const;

  // The header's current top in the table's coordinates: the viewport's
  // visible top inside a pane, zero otherwise.
  int get_header_top() const;

  int get_cell_width() const;
  int get_cell_padding() const;
  int get_column_width(size_t column) const;
  int get_column_x(size_t column) const;
  int get_total_width() const;
  int get_column_at(int x) const;

  // The width the column fits around this cell, and the content width a
  // renderer paints into: the column minus the text origin, the padding and a
  // separator cell on a column with a right neighbour.
  virtual int get_cell_preferred_width(size_t row, size_t column) const;
  virtual int get_cell_text_width(size_t row, size_t column) const;
  bool is_cell_wrapped(size_t column) const;

  // Whether the look-and-feel paints the column separator cells.
  bool is_vertical_lines_shown() const;

  // Whether the look-and-feel paints a separator between the rows.
  bool is_horizontal_lines_shown() const;

  // The thickness of one horizontal grid line in cells or pixels: zero when
  // the lines are off or the theme defines no line. A separator is part of no
  // row's band; the row offsets leave room for it.
  int get_horizontal_line_height() const;

  // Fits the geometry to `available_width`. A weighted column shares the
  // space left after the fixed and content columns; with no weighted column,
  // auto-width columns share a shortfall in proportion to their natural
  // widths, each no narrower than three cells. Zero clears the fit and
  // restores the natural widths. The column model keeps its own widths; the
  // fit lives in the table, and a flexible axis follows the extent the layout
  // assigns.
  void fit_to_width(int available_width);

  // The height counterpart: weighted rows share the space to
  // `available_height`; zero restores the content heights.
  void fit_to_height(int available_height);

  // A manual resize by `delta_cells` character cells:
  //   - a fixed or content column becomes fixed at its new size;
  //   - a weighted column's weight moves so its share changes;
  //   - a lone weighted column (the one filling the rest) becomes fixed
  //     instead, because its weight cannot move its share.
  // The row forms do the same through the model's row rule.
  void resize_column(size_t column, int delta_cells);
  void resize_row(size_t row, int delta_cells);

  // The visible row whose band contains `y` (content coordinates, the content
  // header band excluded): -1 outside the rows. The pinned header band is
  // rejected by get_cell_at, not here.
  int get_row_at(int y) const;
  std::optional<TableCell> get_cell_at(int x, int y) const;

  Rectangle get_header_bounds() const;
  Rectangle get_header_cell_bounds(size_t column) const;
  Rectangle get_row_bounds(size_t row) const;
  // The merged rectangle for a span anchor; empty for a covered cell.
  Rectangle get_cell_bounds(size_t row, size_t column) const;

  // ---- cell spans ------------------------------------------------------

  // The displayed block containing the cell: its anchor and extent after the
  // declared span is clamped to the displayed rows and columns. A cell in no
  // block is a 1x1 span at itself. A covered cell's bounds are empty; clicks,
  // selection, editing and revealing all land on the anchor.
  TableSpan get_cell_span(size_t row, size_t column) const;
  // The displayed multi-cell blocks, in declaration order. The UI paints them
  // after the grid so a block covers the separators inside it.
  size_t get_span_count() const;
  TableSpan get_span_at(size_t index) const;
  // The anchor of the block containing the cell; empty for a 1x1 cell.
  std::optional<TableCell> get_span_anchor(size_t row, size_t column) const;
  bool is_cell_covered(size_t row, size_t column) const;

  // The cell-local x where the cell's text is painted. An editor insets its
  // text the same way, so the edit starts at the painted origin. TreeTable
  // overrides this for its tree column, whose text follows the indentation.
  virtual int get_cell_text_x(size_t row, size_t column) const;

  void select_cell(size_t row, size_t column);
  void scroll_cell_to_visible(size_t row, size_t column);

  bool is_row_selection_enabled() const;
  void set_row_selection_enabled(bool enabled);

  // Whether the body, not the header, paints the focus face. The table is the
  // focus owner in both states; only the header sub-focus differs.
  bool has_cell_focus() const;

  // ---- header focus, sorting and reordering ----------------------------

  bool is_header_focused() const;
  size_t get_header_focused_column() const;
  void focus_header(size_t column);
  void focus_body();

  // Whether the header's sort gesture is meaningful. TreeTable returns false:
  // sorting its visible rows would flatten the hierarchy.
  virtual bool is_sortable() const;

  // Whether the header's Ctrl+Left/Right gesture reorders columns.
  virtual bool is_column_reorder_enabled() const {
    return true;
  }

  std::optional<SortKey> get_sort_key() const;

  // Whether a repeated sort gesture cycles through the model's original row
  // order: ascending -> descending -> original. Off by default, where the
  // gesture only flips the direction. set_sort_key and clear_sort are not
  // affected; clearing restores the current model order, not a snapshot taken
  // when sorting started.
  bool is_sort_cycle_including_original_order() const;
  void set_sort_cycle_including_original_order(bool enabled);

  // Sorts by the column, following the cycle above when it is enabled.
  void sort_by_column(size_t column);
  // Sets or clears the sort key; a cleared key restores the model order.
  void set_sort_key(std::optional<SortKey> key);
  // Restores the model's original row order and clears the sort key.
  void clear_sort();

  // Reorders the displayed columns; the column model fires the move event
  // that keeps the selection, the focused header column and the sort key on
  // the moved column.
  void move_column(size_t from, size_t to);

  int get_visible_row_count() const;
  void set_visible_row_count(int count);

  // Scrollable -----------------------------------------------------------

  Dimension get_preferred_scrollable_viewport_size() const override;
  int get_scrollable_unit_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  int get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  bool get_scrollable_tracks_viewport_width() const override;
  bool get_scrollable_tracks_viewport_width(int available_width) const override;
  bool get_scrollable_tracks_viewport_height() const override;
  bool get_scrollable_tracks_viewport_height(int available_height) const override;

  std::string to_string() const override;

protected:
  Table();

  void init() override;
  void update_ui() override;
  void do_layout() override;
  void add_notify() override;
  void remove_notify() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

  // Interaction seams: TreeTable adds expansion gestures on its tree column
  // and follows the edited node through a model change.
  virtual void on_key_pressed(KeyEvent &e);
  virtual void on_mouse_pressed(MousePressEvent &e);
  virtual void on_mouse_clicked(MouseClickEvent &e);
  virtual void model_changed(ChangeEvent &e);

  // Structural-column hooks, called before the table remaps its own indices,
  // so a subclass that owns a specific column (TreeTable's tree column) can
  // remap it too.
  virtual void column_moved(size_t from, size_t to);
  virtual void column_inserted(size_t index);
  virtual void column_removed(size_t index);

  // A column change remaps the selection through the view's row projection.
  // Table's projection is row_order; TreeTable's rows are unaffected by a
  // column change, so it maps the displayed row to itself.
  virtual std::optional<size_t> get_column_change_model_row(size_t row) const;
  virtual void select_column_change_model_row(size_t model_row, size_t column);

  static size_t mapped_column(size_t column, size_t from, size_t to);
  void refresh_content_size();

  // The spans layout_spans lays out, in model coordinates.
  //   - The default reads the table model.
  //   - TreeTable turns its node-anchored blocks into visible-row spans.
  virtual size_t get_declared_span_count() const;
  virtual TableSpan get_declared_span_at(size_t index) const;

  // The buffer `get_text_at` hands a model that derives text.
  mutable std::string text_scratch;

private:
  std::shared_ptr<TableModel> model;
  std::shared_ptr<TableColumnModel> column_model;
  std::shared_ptr<TableSelectionModel> selection_model;
  std::shared_ptr<TableCellRenderer> cell_renderer;
  std::shared_ptr<TableCellEditor> cell_editor;
  // The editor of the edit in flight; empty when no cell is being edited.
  std::shared_ptr<TableCellEditor> active_editor;

  // The display order of the model's rows; identity until a header sort.
  std::vector<size_t> row_order;
  std::optional<SortKey> sort_key;
  bool sort_cycle_including_original_order = false;

  // The selected row's data identity, kept up to date by selection_changed.
  // A model change consults it before the model has rebuilt its rows, so a
  // proxy that reorders itself can be followed to the row's new place.
  std::optional<size_t> selected_row_identity;

  bool header_focused = false;
  bool header_visible = true;
  size_t header_column = 0;
  bool row_selection = false;
  int visible_row_count = 10;

  // The column-resize gesture: the column whose right edge was grabbed, the
  // x it started at, and the delta already applied in cells. The press also
  // swallows the click that would otherwise sort the header.
  std::optional<size_t> resizing_column;
  int resize_start_x = 0;
  int resize_applied_cells = 0;
  bool suppress_header_click = false;
  std::shared_ptr<TableColumnResizeObserver> resize_observer;

  // Set while the table scrolls a cell into view itself: the viewport
  // listener must not read an intermediate position as the user scrolling the
  // edit under the pinned header.
  bool adjusting_view = false;

  ChangeListener model_listener = std::bind(&Table::model_changed, this, std::placeholders::_1);
  // The viewport whose ChangeEvent the table listens to while it is the
  // viewport's direct view; a nested table's position is the parent's concern.
  ChangeListener viewport_listener = std::bind(&Table::viewport_changed, this, std::placeholders::_1);
  std::weak_ptr<Viewport> scroll_viewport;
  std::function<void(TableColumnModelEvent &)> column_model_listener = std::bind(&Table::column_model_changed, this, std::placeholders::_1);
  std::function<void(TableSelectionEvent &)> selection_listener = std::bind(&Table::selection_changed, this, std::placeholders::_1);

  std::shared_ptr<TableKeyForwarder> key_forwarder;

  // The effective layout: column widths, per-row heights and the row prefix
  // sums (index 0 is the header height). Rebuilt by refresh_content_size,
  // which also caches the smallest extent the axis can reach and whether it
  // has a flexible column or row. The viewport asks those two before it
  // forces the view to its own size.
  std::vector<int> column_widths;
  std::vector<int> row_heights;
  std::vector<int> row_offsets { 0 };
  // The declared spans clamped to displayed rows/columns, anchored in display
  // coordinates; empty when the model declares none.
  std::vector<TableSpan> span_anchors;
  int minimum_width = 0;
  int minimum_height = 0;
  bool flexible_columns = false;
  bool flexible_rows = false;
  // The extents fit_to_width/fit_to_height were given; zero means natural.
  int fitted_width = 0;
  int fitted_height = 0;

  size_t map_row(size_t row) const;
  // The column's natural width; `measure_cells` adds the auto-width cells' own
  // preferred widths, which is skipped by the not-yet-cached fallback.
  int natural_column_width(size_t column, bool measure_cells) const;
  // The passes of refresh_content_size: the span pass clamps the model's
  // blocks to the displayed rows/columns, the column pass measures every
  // cell, the row pass measures at the widths the first one settled.
  void layout_spans();
  void layout_columns();
  void layout_rows();
  // The one body of the two fit setters: an absent extent is left alone.
  void apply_fit(std::optional<int> width, std::optional<int> height);
  void rebuild_row_order();
  void remap_selection_after_sort(size_t model_row);
  void set_selected_model_row(size_t model_row, size_t column);
  // The model row carrying `identity`, or nothing when a change removed it.
  std::optional<size_t> find_model_row_by_identity(size_t identity) const;
  void column_model_changed(TableColumnModelEvent &e);
  void selection_changed(TableSelectionEvent &e);
  void viewport_changed(ChangeEvent &e);
  void notify_scroll_pane();
  std::shared_ptr<Viewport> get_viewport() const;
  bool is_header_at(int y) const;
  // The column whose right edge is the header boundary under `x`, if any.
  std::optional<size_t> get_resize_column_at(int x) const;
  void begin_column_resize(size_t column, int x);
  void drag_column_resize(int x);
  void end_column_resize();
  void clear_header_focus();
  void move_selection(int row_delta, int column_delta);
  void repaint_cell(std::optional<TableCell> const &cell);

  // A component editor started directly (not through start_editing) registers
  // itself so the table's commit, focus and Escape paths can end the edit.
  void adopt_editor(std::shared_ptr<TableCellEditor> const &editor);

  friend class TableKeyForwarder;
  friend class TableColumnResizeObserver;
  friend class TableCellEditor;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);
};

}
