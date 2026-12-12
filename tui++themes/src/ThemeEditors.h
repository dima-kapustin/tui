#pragma once

#include "ThemeActions.h"

#include <tui++/table/TableCellEditor.h>
#include <tui++/table/TableCellRenderer.h>

#include <memory>
#include <vector>

namespace editor {

// The value column's editor. The column holds every kind of theme value, so
// the editor delegates to the one TableCellEditor that suits the cell: a combo
// for a block's `: Name` suffix, an enum, or a value that names a declaration
// (the first item opens the editor for a value written out on the row), a
// check box for a flag, a color button for #RRGGBB, and the default text field
// for everything else.
class ThemeValueCellEditor: public tui::TableCellEditor {
public:
  void start_editing(tui::Table &table, size_t row, size_t column) override;
};

// A value cell: one leading swatch slot on every row, filled for a color, a
// reference's colon, or nothing, so all values share one indent.
class ThemeValueCellRenderer: public tui::TableCellRenderer {
public:
  void paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const override;
};

// The row whose hover overlay is showing: the buttons drawn at the right of
// the tree column. The editor fills it when the pointer moves; the renderer
// only reads it.
class ThemeRowHover {
public:
  int row = -1;
  std::vector<RowActionButton> buttons;
};

// The Object column: inherited properties are drawn in the tree's mute color,
// and a hovered row shows its action glyphs at the column's right edge.
class ThemeNameCellRenderer: public tui::TableCellRenderer {
  std::shared_ptr<ThemeRowHover> hover;

public:
  explicit ThemeNameCellRenderer(std::shared_ptr<ThemeRowHover> hover) :
      hover(std::move(hover)) {
  }

  void paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const override;
};

}
