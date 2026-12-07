#pragma once

#include <tui++/Rectangle.h>

#include <cstddef>
#include <string_view>

namespace tui {

class Graphics;
class List;

// What one list row is painted with. The bounds and the text origin are in the
// row's own coordinates: the look-and-feel hands the renderer a graphics
// clipped and translated to the row, so a renderer never paints over a
// neighbouring row. `text` is valid only for the duration of the call, so a
// renderer that keeps it copies it.
struct ListCellContext {
  List const &list;
  Rectangle row_bounds;
  int text_x;
  // The content width the row is painted into, in screen units.
  int text_width;
  size_t index;
  std::string_view text;
  bool selected;
  bool has_focus;
};

// One row's content for a renderer's size measurement. `text` follows the
// same call-scoped rule as ListCellContext.
struct ListCellMeasure {
  List const &list;
  size_t index;
  std::string_view text;
  int text_width;
};

// Draws one row's content. The look-and-feel paints the row face and the
// selection band, then calls the renderer for the content; a program subclasses
// it for icons, colors or alignment, and installs it with set_cell_renderer.
class ListCellRenderer {
public:
  virtual ~ListCellRenderer() = default;

  // The width of the row's text, in screen units.
  virtual int get_preferred_width(ListCellMeasure const &measure) const;
  // The height the row needs at `measure.text_width`: one line.
  virtual int get_preferred_height(ListCellMeasure const &measure) const;

  virtual void paint_cell(Graphics &g, ListCellContext const &context) const;
};

}
