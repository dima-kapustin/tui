#include <tui++/util/utf-8.h>

#include <cassert>

using namespace tui::util;
using namespace std::string_literals;
using namespace std::string_view_literals;

void test_utf8() {
  // String views stay constexpr on clang + libstdc++; std::string literals do
  // not constant-evaluate there.
  static_assert(glyph_width(""sv) == 0);
  static_assert(glyph_width("a"sv) == 1);
  static_assert(glyph_width("ab"sv) == 2);
  static_assert(glyph_width("⬤"sv) == 1);

  // Fullwidth glyphs:
  static_assert(glyph_width("测"sv) == 2);
  static_assert(glyph_width("测试"sv) == 4);
  static_assert(glyph_width("⚫"sv) == 2);
  static_assert(glyph_width("🪐"sv) == 2);

  // Combining characters:
  static_assert(glyph_width("ā"sv) == 1);
  static_assert(glyph_width("a⃒"sv) == 1);
  static_assert(glyph_width("a̗"sv) == 1);

  // Control characters:
  static_assert(glyph_width("\1"sv) == 0);
  static_assert(glyph_width("a\1a"sv) == 2);

  // Lead-byte classification (constexpr, so asserted at compile time):
  // ASCII is one byte, the multi-byte lead ranges two to four. Continuation
  // bytes (0x80-0xBF) and lead bytes above 0xF7 classify as 2/4 -- the
  // stream's own arithmetic -- and the decoder reports them invalid.
  static_assert(utf8_sequence_length(0x00) == 1);
  static_assert(utf8_sequence_length(0x7F) == 1);
  static_assert(utf8_sequence_length(0x80) == 2);
  static_assert(utf8_sequence_length(0xC2) == 2);
  static_assert(utf8_sequence_length(0xE0) == 3);
  static_assert(utf8_sequence_length(0xF0) == 4);
  static_assert(utf8_sequence_length(0xFF) == 4);

  // Per-character decode used by the text area's windows: the byte length
  // (capped at what is available) and the code point, 0 when the bytes are
  // cut short or invalid.
  {
    auto code = char32_t { };
    assert(utf8_char_decode("A", 1, &code) == 1 and code == 'A');
    assert(utf8_char_decode("测", 3, &code) == 3 and code == 0x6D4B);

    // A window that cuts a sequence reports what is left and decodes nothing.
    auto cut = char32_t { 0xABCD };
    assert(utf8_char_decode("测", 2, &cut) == 2 and cut == 0);
    assert(utf8_char_decode("测", 1, &cut) == 1 and cut == 0);

    // A stray continuation byte: two bytes consumed (its own legacy length),
    // nothing decoded.
    assert(utf8_char_decode("\x80x", 2, &cut) == 2 and cut == 0);
    assert(utf8_char_length("测", 0) == 0);
  }

  // Single code point to UTF-8 and back; values above U+10FFFF are not
  // representable and encode to nothing.
  {
    auto round_trip = [](char32_t cp) {
      auto s = to_utf8(cp);
      auto back = char32_t { };
      return mb_to_c32(s.data(), s.size(), &back) == (int) s.size() and back == cp;
    };
    assert(round_trip('A'));
    assert(round_trip(0x7FF));
    assert(round_trip(0x800));
    assert(round_trip(0xFFFF));
    assert(round_trip(0x10000));
    assert(round_trip(0x10FFFF));
    assert(to_utf8(char32_t(0x110000)).empty());
  }

  // The destination bound stops encoding before a partial sequence; the
  // caller's buffer is never overrun.
  {
    auto text = L"é";
    char buffer[2] = { };
    assert(to_utf8(text, text + 1, buffer, buffer + 2) == 2);
    assert(buffer[0] == '\xC3' and buffer[1] == '\xA9');

    char tight[1] = { };
    assert(to_utf8(text, text + 1, tight, tight + 1) == 0);
    assert(tight[0] == 0);
  }

  // A NUL inside a sized wide range is a code point, not a terminator; the
  // single-unit and char32_t overloads agree, and the decoders keep it.
  {
    auto text = std::wstring { L'a', L'\0', L'b' };
    assert(to_utf8(text) == std::string("a\0b", 3));
    assert(to_utf8(wchar_t(0)) == std::string(1, '\0'));
    assert(to_utf8(char32_t(0)) == std::string(1, '\0'));

    auto bytes = std::string("a\0b", 3);
    auto code = char32_t { 42 };
    assert(mb_to_c32(bytes.data() + 1, 1, &code) == 1 and code == 0);
    assert((to_u32(bytes) == std::u32string { U'a', U'\0', U'b' }));
    assert(from_utf8(bytes) == text);

    static_assert(glyph_width("\0", 1) == 0);
  }

  // A 4-byte scalar needs all four destination bytes; a shorter destination
  // writes nothing. A UTF-16 pair encodes the same scalar.
  {
    auto const astral = char32_t { 0x1FA90 };
    char buffer[4] = { };
    assert(c32_to_mb(astral, buffer, buffer + 3) == 0);
    assert(c32_to_mb(astral, buffer, buffer + 4) == 4);
    assert(buffer[0] == '\xF0' and buffer[1] == '\x9F' and buffer[2] == '\xAA' and buffer[3] == '\x90');

    assert(to_utf8(std::wstring { L"🪐" }) == std::string("\xF0\x9F\xAA\x90", 4));

    auto pair = std::u16string { char16_t(0xD83E), char16_t(0xDE90) };
    char pair_utf8[4] = { };
    assert(to_utf8(pair.data(), pair.data() + pair.size(), pair_utf8, pair_utf8 + 4) == 4);
    assert(pair_utf8[0] == '\xF0' and pair_utf8[1] == '\x9F' and pair_utf8[2] == '\xAA' and pair_utf8[3] == '\x90');
  }

  // A code point that does not fit is skipped; a later shorter code point can
  // use the remaining bytes.
  {
    auto text = std::wstring { L'é', L'a' };
    char buffer[1] = { };
    assert(to_utf8(text.data(), text.data() + text.size(), buffer, buffer + 1) == 1);
    assert(buffer[0] == 'a');
  }

  // A trailing high surrogate ends the conversion instead of advancing past
  // the input range.
  {
    auto text = std::u16string { char16_t(0xD800) };
    char buffer[4] = { };
    assert(to_utf8(text.data(), text.data() + text.size(), buffer, buffer + 4) == 0);
  }

  // The SWAR width path must agree with the per-character reading on long
  // ASCII runs (including the ASCII controls: C0/DEL take no cell, line feed
  // takes one) and on text that mixes ASCII with wide, combining and astral
  // characters.
  {
    auto ascii = std::string(300, 'a');
    ascii[100] = '\t'; // a C0 control: no cell
    ascii[200] = '\n'; // line feed takes one cell
    ascii[250] = char(0x7F); // DEL: no cell
    auto fast = glyph_width(ascii.data(), ascii.size());
    auto scalar = detail::scalar_glyph_width(ascii.data(), ascii.size());
    assert(fast == scalar);
    assert(glyph_width(ascii) == 298);

    auto mixed = "ascii prefix 测 wide ⚫ combining a\xCC\x81 tail"s;
    assert(glyph_width(mixed) == 40);

    assert(ascii_prefix_length("abc", 3) == 3);
    assert(ascii_prefix_length("abc\xC2\xA2" "def", 8) == 3);
    assert(ascii_prefix_length("\x80", 1) == 0);
    assert(ascii_prefix_length(std::string(20, 'x').data(), 20) == 20);

    // Control runs that end right at an eight-byte SWAR step (7 and 9 cell
    // runs around the boundary) and multi-byte characters must keep the run
    // counting in step with the per-character reading.
    auto tricky = std::string { };
    tricky.append(7, '\x01');
    tricky.append(9, 'x');
    tricky += "\xC2\xA2"; // cent sign: one cell
    tricky.append(6, '\x7F');
    tricky.append(10, 'y');
    assert(glyph_width(tricky.data(), tricky.size()) == detail::scalar_glyph_width(tricky.data(), tricky.size()));
    assert(glyph_width(tricky) == 20); // 9 x + 1 cent + 10 y
  }
}
