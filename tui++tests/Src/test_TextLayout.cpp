// Exercises the shared word-wrap utility: hard lines, spaces, long words,
// wide glyphs, combining marks, tabs and the no-wrap width.
#include <tui++/TextMetrics.h>
#include <tui++/util/TextLayout.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

CellTextMetrics metrics { Font { } };

std::vector<util::WrappedLine> wrap(std::string_view text, int max_width) {
  return util::wrap_text(text, max_width, metrics);
}

void check_line(util::WrappedLine const &line, std::string_view text, int width) {
  CHECK(line.text == text);
  CHECK(line.width == width);
}

}

void test_TextLayout() {
  // Empty input is one empty line.
  auto empty = wrap("", 10);
  CHECK(empty.size() == 1);
  check_line(empty[0], "", 0);

  // ASCII wraps at the space and the break drops it.
  auto ascii = wrap("hello world", 5);
  CHECK(ascii.size() == 2);
  check_line(ascii[0], "hello", 5);
  check_line(ascii[1], "world", 5);

  auto exact = wrap("abc def", 3);
  CHECK(exact.size() == 2);
  check_line(exact[0], "abc", 3);
  check_line(exact[1], "def", 3);

  // A word wider than the line breaks at a glyph boundary.
  auto long_word = wrap("abcdefgh", 3);
  CHECK(long_word.size() == 3);
  check_line(long_word[0], "abc", 3);
  check_line(long_word[1], "def", 3);
  check_line(long_word[2], "gh", 2);

  // A wide glyph measures two cells and is wrapped whole, never straddling
  // the right edge.
  auto wide = wrap("a\xE3\x81\x82", 2);
  CHECK(wide.size() == 2);
  check_line(wide[0], "a", 1);
  check_line(wide[1], "\xE3\x81\x82", 2);

  // A glyph wider than the whole line still makes progress.
  auto narrow = wrap("\xE3\x81\x82", 1);
  CHECK(narrow.size() == 1);
  check_line(narrow[0], "\xE3\x81\x82", 2);

  // A combining mark adds no width and stays with the glyph it attaches to.
  auto combining = wrap("ae\xCC\x81", 2);
  CHECK(combining.size() == 1);
  check_line(combining[0], "ae\xCC\x81", 2);

  auto split_combining = wrap("ab\xCC\x81", 1);
  CHECK(split_combining.size() == 2);
  check_line(split_combining[0], "a", 1);
  check_line(split_combining[1], "b\xCC\x81", 1);

  // A tab is four cells of space; other controls become '?'.
  auto tabs = wrap("a\tb", 10);
  CHECK(tabs.size() == 1);
  check_line(tabs[0], "a    b", 6);

  auto control = wrap("a\x01" "b", 10);
  CHECK(control.size() == 1);
  check_line(control[0], "a?b", 3);

  // Hard lines split on '\n', with a trailing '\r' stripped.
  auto hard = wrap("one\r\ntwo", 10);
  CHECK(hard.size() == 2);
  check_line(hard[0], "one", 3);
  check_line(hard[1], "two", 3);

  // A hard break at the end still yields the empty last line.
  auto trailing_break = wrap("one\n", 10);
  CHECK(trailing_break.size() == 2);
  check_line(trailing_break[0], "one", 3);
  check_line(trailing_break[1], "", 0);

  // Trailing spaces are trimmed from a line.
  auto trailing = wrap("ab   ", 10);
  CHECK(trailing.size() == 1);
  check_line(trailing[0], "ab", 2);

  // A non-positive width disables wrapping: one line per hard line.
  auto no_wrap = wrap("a b\nc", 0);
  CHECK(no_wrap.size() == 2);
  check_line(no_wrap[0], "a b", 3);
  check_line(no_wrap[1], "c", 1);
}
