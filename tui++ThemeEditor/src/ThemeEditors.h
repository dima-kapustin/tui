#pragma once

#include <tui++/table/TableCellEditor.h>
#include <tui++/table/TableCellRenderer.h>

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

// A color value: a filled swatch followed by its #RRGGBB text.
class ThemeValueCellRenderer: public tui::TableCellRenderer {
public:
  void paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const override;
};

// The Object column: inherited properties are drawn in the tree's mute color.
class ThemeNameCellRenderer: public tui::TableCellRenderer {
public:
  void paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const override;
};

}
