#pragma once

// PaintSnapshot - a headless render of the text screen: the emitted escape
// stream is decoded into a fixed cell grid (glyph, foreground, background and
// attributes), so a test can pin what a component paints without a terminal.
//
// A wide glyph occupies its first cell and leaves a continuation cell after
// it; a zero-width mark joins the previous cell's glyph. Text dumps write a
// space for a continuation, so every row keeps its column count.
//
// capture(size) performs a full repaint of the running text screen and decodes
// it; decode(stream, size) is the pure form for a stream a caller captured.
//
// The utility is for the tree's tests and diagnostics and is not installed
// with the library headers.

#include <tui++/Attributes.h>
#include <tui++/Color.h>
#include <tui++/Dimension.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui::util {

class PaintSnapshot {
public:
  struct Cell {
    std::string glyph = " ";
    std::optional<Color> foreground;
    std::optional<Color> background;
    Attributes attributes;
    // The cell after a wide glyph: it is covered by the glyph before it.
    bool continuation = false;

    bool operator==(Cell const &) const = default;
  };

  PaintSnapshot() = default;

  explicit PaintSnapshot(Dimension size);

  // Repaints `screen` from scratch and decodes the emission. Only the text
  // backend can be captured; a graphic screen yields an empty snapshot.
  static PaintSnapshot capture(Dimension size);

  static PaintSnapshot decode(std::string_view stream, Dimension size);

  Dimension get_size() const {
    return this->size;
  }

  Cell const& at(int x, int y) const;

  Cell& at(int x, int y);

  // The glyph rows, one line per row.
  std::string to_text() const;

  // The glyph rows plus a compact style annotation for every cell whose
  // style differs from the default: " <x>:<fg>/<bg>/<attributes>". The
  // default cell carries no annotation, so a styled golden is readable.
  std::string to_styled_text() const;

  bool operator==(PaintSnapshot const &) const = default;

private:
  Dimension size;
  std::vector<Cell> cells;
};

}
