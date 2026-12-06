#include <tui++/util/TextLayout.h>

#include <tui++/util/unicode.h>
#include <tui++/util/utf-8.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::util {

namespace {

struct Glyph {
  std::string bytes;
  int width;
  bool space;
};

// The hard line with tabs expanded and controls replaced, one entry per
// glyph so a break falls between glyphs and never inside a wide one. The
// bytes are decoded one code point at a time: CharIterator skips control and
// combining characters, both of which the wrapper must see.
std::vector<Glyph> expand(std::string_view line, TextMetrics const &metrics) {
  auto glyphs = std::vector<Glyph> { };
  auto pos = std::size_t(0);
  while (pos < line.size()) {
    auto code = char32_t { };
    auto length = mb_to_c32(line.data() + pos, line.size() - pos, &code);
    if (length <= 0) {
      // Malformed or incomplete UTF-8: consume one byte, keep it printable.
      glyphs.push_back({ "?", metrics.get_char_width(U'?'), false });
      ++pos;
      continue;
    }

    auto bytes = std::string(line.substr(pos, std::size_t(length)));
    pos += std::size_t(length);
    if (code == U'\t') {
      for (auto i = 0; i < 4; ++i) {
        glyphs.push_back({ " ", metrics.get_char_width(U' '), true });
      }
    } else if (unicode::is_control(code)) {
      glyphs.push_back({ "?", metrics.get_char_width(U'?'), false });
    } else {
      glyphs.push_back({ std::move(bytes), metrics.get_char_width(code), code == U' ' });
    }
  }
  return glyphs;
}

// Wraps one hard line. `emit` drops a segment that trims to nothing, so a run
// of spaces only costs the break it is; the caller supplies the empty line a
// hard line with no text yields.
std::vector<WrappedLine> wrap_line(std::string_view line, int max_width, TextMetrics const &metrics) {
  auto glyphs = expand(line, metrics);
  auto lines = std::vector<WrappedLine> { };

  auto emit = [&](std::size_t first, std::size_t last, bool trim) {
    while (trim and last > first and glyphs[last - 1].space) {
      --last;
    }
    auto text = std::string { };
    auto width = 0;
    for (auto i = first; i < last; ++i) {
      text += glyphs[i].bytes;
      width += glyphs[i].width;
    }
    if (not text.empty()) {
      lines.push_back({ std::move(text), width });
    }
  };

  if (max_width <= 0) {
    emit(0, glyphs.size(), false);
  } else {
    auto i = std::size_t(0);
    while (i < glyphs.size()) {
      auto end = i;
      auto width = 0;
      auto last_space = std::string_view::npos;
      while (end < glyphs.size()) {
        auto const &glyph = glyphs[end];
        // An empty line always takes one glyph, so a wide glyph wider than
        // the whole line still advances.
        if (width + glyph.width > max_width and end > i) {
          break;
        }
        width += glyph.width;
        if (glyph.space) {
          last_space = end;
        }
        ++end;
      }

      if (end == glyphs.size()) {
        emit(i, end, true);
        break;
      }
      if (last_space != std::string_view::npos) {
        // The word after the last space starts the next line.
        emit(i, last_space, true);
        i = last_space + 1;
      } else {
        // No space to break at: the word itself is wider than the line.
        auto stop = end > i ? end : i + 1;
        emit(i, stop, false);
        i = stop;
      }
      // The spaces that followed the break are not content of the next line.
      while (i < glyphs.size() and glyphs[i].space) {
        ++i;
      }
    }
  }

  if (lines.empty()) {
    lines.push_back({ std::string { }, 0 });
  }
  return lines;
}

}

std::vector<WrappedLine> wrap_text(std::string_view text, int max_width, TextMetrics const &metrics) {
  auto lines = std::vector<WrappedLine> { };
  auto pos = std::size_t(0);
  while (true) {
    auto next = text.find('\n', pos);
    auto line = text.substr(pos, next == std::string_view::npos ? text.size() - pos : next - pos);
    if (not line.empty() and line.back() == '\r') {
      line.remove_suffix(1);
    }
    for (auto &&wrapped : wrap_line(line, max_width, metrics)) {
      lines.push_back(std::move(wrapped));
    }
    if (next == std::string_view::npos) {
      break;
    }
    pos = next + 1;
  }
  return lines;
}

}
