#pragma once

#include <tui++/Font.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace tui {

// One rasterized glyph: coverage values (0 transparent, 255 full ink) over a
// width x height box, placed relative to the pen position and the top of the
// line box.
struct GlyphMask {
  std::vector<uint8_t> coverage;
  int width = 0;
  int height = 0;
  int left = 0;
  int top = 0;
};

// Rasterizes text for the sixel backend from the embedded monospaced outline
// face (DejaVu Sans Mono): outline glyphs at the requested pixel size, and the
// face's .notdef box for a code it lacks. The Font family name is not
// resolved; the embedded face serves every family.
//
// Each glyph is rasterized at a multiple of its pixel size and box-filtered
// down, so the coverage the compositor quantizes carries sub-pixel stem and
// diagonal edges. The face is rasterized on demand and cached, so a repaint
// only composites coverage bytes. The scale is chosen so one advance is exactly
// `size` pixels: the fixed cell grid belongs to the screen, not to the face.
class SixelFont {
  struct Impl;

  std::unique_ptr<Impl> impl;

public:
  // `levels` is the number of antialiasing shades; 0 or 1 draws a hard-edged
  // glyph. `stem_darkening` (percent) pushes partial coverage darker before
  // caching, so outline stems at a small pixel size keep the weight the
  // terminal's hinted cell font has; 0 keeps the raw coverage. `unit_aspect`
  // is the displayed height over width of one framebuffer pixel: glyph ink is
  // rasterized compressed vertically by it so the face keeps its proportions
  // on a screen that stretches its pixels vertically.
  explicit SixelFont(int levels = 16, int stem_darkening = 0, double unit_aspect = 1.0);
  ~SixelFont();

  SixelFont(SixelFont const&) = delete;
  SixelFont& operator=(SixelFont const&) = delete;

  // The glyph for `code` at `size` pixels wide (one advance), in `style`.
  // Never absent: a code the face lacks draws its .notdef box. The reference
  // is valid for the life of the font, except that growing the cache past its
  // limit clears it.
  GlyphMask const& get(char32_t code, int size, Font::Style style);

  // True when the embedded outline face parsed; false means every glyph is
  // empty.
  bool has_face() const;
};

}
