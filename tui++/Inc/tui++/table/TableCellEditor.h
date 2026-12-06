#pragma once

#include <tui++/CellValue.h>
#include <tui++/table/TableCell.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace tui {

class Component;
class Table;
class TableCellEditorKeyForwarder;
class TextField;

// Edits one visible table cell in place: a component laid over the cell while
// the row and column stay in the model. The default component is a TextField
// whose text is converted through Table::value_from_text, so a typed cell
// keeps its type; a subclass overrides create_component, prepare_component
// and get_value for a combo box, a check box or another editor.
//
// The Table owns the editor and is held weakly here: the component's listeners
// and the Escape forwarder capture the editor weakly, so an editor retained by
// a program after the table is gone is inert rather than dangling.
class TableCellEditor: public std::enable_shared_from_this<TableCellEditor> {
public:
  TableCellEditor();
  virtual ~TableCellEditor();

  // An editor already in flight is cancelled first. A cell outside the table,
  // or one the model marks read-only, is rejected: only a cell the table
  // paints and the model edits can be edited.
  virtual void start_editing(Table &table, size_t row, size_t column);

  // Ends the edit: reads the component's value first (a focus-loss listener
  // fired by the teardown must not re-enter), hides and removes the component,
  // then commits through the table and gives the table the focus back.
  virtual void stop_editing(bool commit);

  // Ends the edit without taking the focus back: the focus-loss path, where
  // another component (a menu, a dialog) has already received it.
  virtual void stop_editing(bool commit, bool restore_focus);

  // Commits through the table, which clears its active editor before reading
  // the component's value; the ActionEvent listeners use this rather than
  // stopping the editor behind the table's back.
  void commit_edit();

  virtual bool is_editing() const;

  std::optional<TableCell> get_cell() const;

  // The table being edited; empty before the first start_editing and after it
  // ends (or when the table is gone).
  std::shared_ptr<Table> get_table() const;

  // The text field the default editor creates; empty for a component editor.
  std::shared_ptr<TextField> get_text_field() const;

  // How many clicks start an edit: 2 for the default double-click, 1 for a
  // cell whose editor is a toggle (a check box). The table asks the column's
  // editor, so one column can start on a single click while another keeps the
  // double-click.
  unsigned get_click_count_to_start() const;
  void set_click_count_to_start(unsigned count);

  // Repositions the component over the edited cell; a row move, a column
  // width change or a backend switch changes the metrics.
  virtual void update_bounds();

  // Moves an edit in flight to another cell without ending it: TreeTable uses
  // this when an insertion shifts the edited node's visible row.
  virtual void move_to(size_t row, size_t column);

protected:
  // The component seams. The base creates, parents, sizes, focuses and tears
  // down the component; a subclass supplies it and maps the cell value. `text`
  // is call-scoped and is clobbered by another fetch from the same table.
  virtual std::shared_ptr<Component> create_component();
  virtual void prepare_component(CellValue const &value, std::string_view text);
  virtual CellValue get_value() const;

  // Called after the component owns the focus; a combo opens its dropdown here.
  virtual void editor_started();

  // Consumes Escape when the component needs it (an open dropdown); false lets
  // the editor cancel the edit.
  virtual bool handle_escape();

  // The focus-loss commit waits while a popup is open, so opening the popup is
  // not mistaken for leaving the cell.
  virtual bool is_popup_open() const;

  std::shared_ptr<Component> get_component() const;

private:
  std::weak_ptr<Table> table;
  std::optional<TableCell> cell;
  std::shared_ptr<Component> component;
  std::shared_ptr<TableCellEditorKeyForwarder> key_forwarder;
  unsigned click_count_to_start = 2;

  void wire_component();

  friend class TableCellEditorKeyForwarder;
};

}
