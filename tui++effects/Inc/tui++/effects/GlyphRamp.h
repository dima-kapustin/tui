#pragma once

#include <tui++/Char.h>

#include <cstddef>
#include <string_view>
#include <vector>

namespace tui::effects {

// An ordered set of glyphs an effect steps through as progress rises: the
// symbol a transition shows is the one at its current progress.
class GlyphRamp {
public:
  GlyphRamp() = default;
  explicit GlyphRamp(std::vector<Char> symbols);
  explicit GlyphRamp(std::string_view symbols);

  bool empty() const {
    return this->symbols.empty();
  }

  std::size_t size() const {
    return this->symbols.size();
  }

  std::vector<Char> const& get_symbols() const {
    return this->symbols;
  }

  // The symbol for `progress` 0..1: the ramp is split into equal steps, so 0
  // picks the first symbol and 1 the last; an empty ramp yields a space.
  Char at(double progress) const;

  // The built-in ramps:
  //   - shades: Unicode shade blocks from solid to light (U+2588..U+2591),
  //   - blocks: lower-to-upper block elements (U+2581..U+2588),
  //   - ascii: an ASCII density ramp from dense to sparse.
  static GlyphRamp shades();
  static GlyphRamp blocks();
  static GlyphRamp ascii();

private:
  std::vector<Char> symbols;
};

}
