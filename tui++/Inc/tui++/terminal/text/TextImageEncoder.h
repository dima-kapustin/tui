#pragma once

#include <tui++/Char.h>
#include <tui++/Color.h>
#include <tui++/Image.h>
#include <tui++/Rectangle.h>

#include <optional>
#include <vector>

namespace tui {

// One cell of a block-rendered image: `glyph` is the block whose 4x8 ink mask
// best matches the cell's samples, and the two colors are the averages of the
// foreground and background sample groups.
struct ImageCell {
  int x, y;
  Char glyph;
  Color foreground;
  Color background;
};

enum class GlyphSet {
  // The symbols the toolkit's own text theme already relies on (the block
  // shades and the light box drawing) plus the half blocks.
  SAFE,
  // The full Block Elements range the renderer can match: the vertical and
  // horizontal eighths, the quadrants and the small square. Sharper pictures,
  // but a font without those ranges shows the terminal's placeholder.
  FULL
};

class TextImageEncoder {
public:
  // Samples `image` into the cells of `dest` that lie inside `clip`; both
  // rectangles are in the text screen's cell coordinates.
  //   - The image is stretched over the whole `dest` before clipping, so a
  //     FILL rectangle that overflows its component crops rather than shrinks.
  //   - `background` composites a sample's alpha; without one, a partly
  //     transparent sample is read as opaque and a fully transparent cell is
  //     skipped.
  static std::vector<ImageCell> encode(Image const &image, Rectangle const &dest, Rectangle const &clip, std::optional<Color> const &background = std::nullopt, GlyphSet glyph_set = GlyphSet::SAFE);
};

}
