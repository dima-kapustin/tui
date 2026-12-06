#pragma once

#include <tui++/TextMetrics.h>

#include <string>
#include <string_view>
#include <vector>

namespace tui::util {

// One wrapped line and its width in the metrics' units (cells or pixels).
struct WrappedLine {
  std::string text;
  int width;
};

// Splits `text` into hard lines on '\n' and wraps each to `max_width` in the
// metrics' units.
//
//   - An empty input is one empty line; a trailing '\r' is stripped from every
//     hard line.
//   - A '\t' becomes four spaces and any other control character becomes '?',
//     so the result never carries a control byte.
//   - Wrapping happens at spaces (trailing spaces of a line are trimmed); a
//     word wider than `max_width` breaks between glyphs, never across a wide
//     one, and a glyph wider than the whole line still makes progress.
//   - `max_width <= 0` disables wrapping: one line per hard line.
//
// Always returns at least one line.
std::vector<WrappedLine> wrap_text(std::string_view text, int max_width, TextMetrics const &metrics);

}
