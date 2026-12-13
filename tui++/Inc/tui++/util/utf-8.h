#pragma once

// UTF-8 helpers shared by the whole toolkit: multi-byte <-> code point
// conversion, sequence classification, cell-width measurement of UTF-8 text
// and wide/UTF-16 interop. Everything byte-level lives here; per-code-point
// classification (control/combining/full-width tables) lives in unicode.h.
//
// The hot text paths (text measurement, line painting) are dominated by
// ASCII, so glyph_width() scores whole ASCII runs eight bytes at a time with
// SWAR ("SIMD within a register", the technique glibc's strlen and StringZilla
// use) before falling back to the per-character decoder. The scalar decoders
// stay constexpr for the constant-expression paths (Char, static assertions).

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>

#include <tui++/util/string.h>
#include <tui++/util/unicode.h>

namespace tui::util {

// Decodes one UTF-8 sequence at `utf8` (at most `size` bytes).
//   - returns the sequence length, -2 when the sequence is incomplete, or -1
//     for an invalid lead byte;
//   - a NUL byte is U+0000, not an end marker; only `size == 0` is the end.
constexpr int mb_to_c32(const char *utf8, std::size_t size, char32_t *c32) {
  if (size == 0) {
    return 0;
  }

  // Explicitly cast to unsigned char to prevent sign extension traps
  const auto c0 = static_cast<unsigned char>(utf8[0]);

  // 1-byte code point (ASCII: 0x00 - 0x7F)
  if (c0 <= 0x7F) {
    *c32 = c0;
    return 1;
  }

  // 2-byte code point (0xC0 - 0xDF)
  if ((c0 & 0xE0) == 0xC0) {
    if (size < 2)
      return -2; // incomplete

    const auto c1 = static_cast<unsigned char>(utf8[1]);
    *c32 = (static_cast<char32_t>(c0 & 0x1F) << 6) | (c1 & 0x3F);
    return 2;
  }

  // 3-byte code point (0xE0 - 0xEF)
  if ((c0 & 0xF0) == 0xE0) {
    if (size < 3)
      return -2; // incomplete

    const auto c1 = static_cast<unsigned char>(utf8[1]);
    const auto c2 = static_cast<unsigned char>(utf8[2]);
    *c32 = (static_cast<char32_t>(c0 & 0x0F) << 12) | (static_cast<char32_t>(c1 & 0x3F) << 6) | (c2 & 0x3F);
    return 3;
  }

  // 4-byte code point (0xF0 - 0xF7)
  if ((c0 & 0xF8) == 0xF0) {
    if (size < 4)
      return -2; // incomplete

    const auto c1 = static_cast<unsigned char>(utf8[1]);
    const auto c2 = static_cast<unsigned char>(utf8[2]);
    const auto c3 = static_cast<unsigned char>(utf8[3]);
    *c32 = (static_cast<char32_t>(c0 & 0x07) << 18) | (static_cast<char32_t>(c1 & 0x3F) << 12) | (static_cast<char32_t>(c2 & 0x3F) << 6) | (c3 & 0x3F);
    return 4;
  }

  return -1; // invalid
}

constexpr int mb_to_c32(const u8string &str, char32_t *c32) {
  return mb_to_c32(str.data(), str.length(), c32);
}

constexpr int mb_to_c32(const u8string_view &str, char32_t *c32) {
  return mb_to_c32(str.data(), str.length(), c32);
}

// Byte length of the UTF-8 sequence a lead byte announces (1..4). Mirrors
// the stream's own arithmetic: continuation bytes (0x80-0xBF) and lead bytes
// above 0xF7 classify as 2/4 so callers never stall on malformed input; the
// decoder (mb_to_c32) reports those as invalid.
constexpr int utf8_sequence_length(std::uint8_t first) noexcept {
  if (first < 0x80) {
    return 1;
  }
  if (first < 0xE0) {
    return 2;
  }
  if (first < 0xF0) {
    return 3;
  }
  return 4;
}

// Length of the sequence starting at `utf8`, capped at the bytes available:
// a sequence a buffer cuts short (the end of a window, end of the document)
// reports the bytes that are left instead of over-reading.
constexpr int utf8_char_length(const char *utf8, std::size_t available) noexcept {
  if (available == 0) {
    return 0;
  }
  auto const length = std::size_t(utf8_sequence_length(std::uint8_t(utf8[0])));
  return int(std::min(length, available));
}

// Decodes the sequence starting at `utf8` and returns its (capped) byte
// length. `*code` receives the code point, or 0 when the bytes do not form a
// complete, valid sequence.
constexpr int utf8_char_decode(const char *utf8, std::size_t available, char32_t *code) noexcept {
  auto const length = utf8_char_length(utf8, available);
  if (length == 0 or mb_to_c32(utf8, std::size_t(length), code) <= 0) {
    *code = 0;
  }
  return length;
}

// Writes the UTF-8 encoding of `c` into [mb, me).
//   - returns 1-4 when the encoding fits;
//   - returns 0 when the destination has no room or `c` is above U+10FFFF.
// `c` is trusted to be a Unicode scalar value; surrogates are not rejected.
constexpr size_t c32_to_mb(char32_t c, char *mb, char *me) {
  auto const available = me - mb;
  // 1 byte UTF-8 (0x00 - 0x7F)
  if (c <= 0x7F) {
    if (available < 1) {
      return 0;
    }
    mb[0] = static_cast<char>(c);
    return 1;
  }

  // 2 bytes UTF-8 (0x80 - 0x7FF)
  if (c <= 0x7FF) {
    if (available < 2) {
      return 0;
    }
    mb[0] = static_cast<char>(0xC0 | (c >> 6));
    mb[1] = static_cast<char>(0x80 | (c & 0x3F));
    return 2;
  }

  // 3 bytes UTF-8 (0x800 - 0xFFFF)
  if (c <= 0xFFFF) {
    if (available < 3) {
      return 0;
    }
    mb[0] = static_cast<char>(0xE0 | (c >> 12));
    mb[1] = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    mb[2] = static_cast<char>(0x80 | (c & 0x3F));
    return 3;
  }

  // 4 bytes UTF-8 (0x10000 - 0x10FFFF)
  if (c <= 0x10FFFF) {
    if (available < 4) {
      return 0;
    }
    mb[0] = static_cast<char>(0xF0 | (c >> 18));
    mb[1] = static_cast<char>(0x80 | ((c >> 12) & 0x3F));
    mb[2] = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    mb[3] = static_cast<char>(0x80 | (c & 0x3F));
    return 4;
  }

  return 0;
}

namespace detail {

constexpr std::uint64_t ones64() noexcept {
  return 0x0101'0101'0101'0101ull;
}

constexpr std::uint64_t high_bits64() noexcept {
  return 0x8080'8080'8080'8080ull;
}

constexpr bool has_high_bit(std::uint64_t chunk) noexcept {
  return bool(chunk & high_bits64());
}

// One high bit per byte lane whose byte lies in [first, last). Per-lane
// exact for all-ASCII chunks: b >= n  <=>  b + (0x80 - n) >= 0x80, and the
// per-lane sums never reach 0x100 (max 0x7F + 0x7F), so no carry can leak
// between lanes -- unlike the classic subtract-based "hasless" SWAR test,
// whose borrow chains make per-lane counts inexact.
constexpr std::uint64_t lanes_in(std::uint64_t chunk, unsigned first, unsigned last) noexcept {
  auto const ge_first = chunk + ones64() * (0x80 - first);
  auto const ge_last = chunk + ones64() * (0x80 - last);
  return ge_first & ~ge_last & high_bits64();
}

// The number of lanes of an all-ASCII chunk that occupy one terminal cell:
// printable ASCII plus line feed. Everything else below 0x80 is a C0/DEL
// control character and takes no cell (see unicode::is_control).
constexpr std::size_t ascii_cell_lanes(std::uint64_t chunk) noexcept {
  auto const cells = lanes_in(chunk, 0x20, 0x7F) | lanes_in(chunk, 0x0A, 0x0B);
  return std::popcount(cells);
}

struct ClusterStep {
  std::size_t length = 1;
  int width = 0;
};

constexpr ClusterStep cluster_step(const char *utf8, std::size_t size);

// The reference scalar implementation. Constant evaluation cannot run the
// SWAR path (it reads the bytes through memcpy), so glyph_width() keeps this
// for is_constant_evaluated() -- static assertions and constexpr call sites
// get exactly the historical code.
constexpr std::size_t scalar_glyph_width(const char *utf8, std::size_t size) {
  auto width = std::size_t { 0 };
  auto index = std::size_t { 0 };
  while (index < size) {
    auto step = cluster_step(utf8 + index, size - index);
    width += std::size_t(std::max(0, step.width));
    index += step.length;
  }
  return width;
}

constexpr bool is_emoji_modifier(char32_t cp) {
  return cp >= 0x1F3FB and cp <= 0x1F3FF;
}

constexpr bool is_regional_indicator(char32_t cp) {
  return cp >= 0x1F1E6 and cp <= 0x1F1FF;
}

constexpr bool is_emoji_tag(char32_t cp) {
  return cp >= 0xE0020 and cp <= 0xE007F;
}

// The bytes and terminal cells of the grapheme cluster starting at `utf8`.
// The scope is the emoji presentation the terminal composes: a base with VS16
// is its two-cell emoji form, emoji modifiers and ZWJ continuations fold into
// the base, a regional-indicator pair is one flag, and combining marks ride
// the base. This is not a full UAX #29 segmentation (no Indic conjuncts).
constexpr ClusterStep cluster_step(const char *utf8, std::size_t size) {
  auto cp = char32_t { };
  auto length = mb_to_c32(utf8, size, &cp);
  if (length <= 0) {
    return { 1, 0 };
  }
  auto width = unicode::glyph_width(cp);
  if (width < 0) {
    width = 0;
  }
  auto used = std::size_t(length);

  if (is_regional_indicator(cp)) {
    if (used < size) {
      auto next = char32_t { };
      auto next_length = mb_to_c32(utf8 + used, size - used, &next);
      if (next_length > 0 and is_regional_indicator(next)) {
        used += std::size_t(next_length);
      }
    }
    return { used, 2 };
  }

  for (;;) {
    if (used >= size) {
      break;
    }
    auto next = char32_t { };
    auto next_length = mb_to_c32(utf8 + used, size - used, &next);
    if (next_length <= 0) {
      break;
    }
    if (next == 0xFE0F) {
      // VS16 asks for the emoji form; the base then takes two cells.
      if (width < 2) {
        width = 2;
      }
      used += std::size_t(next_length);
      continue;
    }
    if (next == 0xFE0E) {
      used += std::size_t(next_length);
      continue;
    }
    if (next == 0x200D) {
      used += std::size_t(next_length);
      if (used >= size) {
        break;
      }
      auto continuation = char32_t { };
      auto continuation_length = mb_to_c32(utf8 + used, size - used, &continuation);
      if (continuation_length > 0 and (unicode::is_full_width(continuation) or is_emoji_modifier(continuation))) {
        width = 2;
        used += std::size_t(continuation_length);
        continue;
      }
      continue;
    }
    if (is_emoji_modifier(next) or is_emoji_tag(next) or unicode::is_combining(next)) {
      if (is_emoji_modifier(next)) {
        width = 2;
      }
      used += std::size_t(next_length);
      continue;
    }
    break;
  }

  return { used, width };
}

} // namespace detail

constexpr std::size_t glyph_width(const char *utf8, std::size_t size) {
  if (std::is_constant_evaluated()) {
    return detail::scalar_glyph_width(utf8, size);
  }

  auto width = std::size_t { 0 };
  auto index = std::size_t { 0 };
  while (index < size) {
    // Whole ASCII runs score eight bytes at a time; the lane arithmetic
    // assumes the little-endian lane order the chunk is read in.
    if constexpr (std::endian::native == std::endian::little) {
      while (size - index >= 8) {
        auto chunk = std::uint64_t { };
        std::memcpy(&chunk, utf8 + index, sizeof(chunk));
        if (detail::has_high_bit(chunk)) {
          break; // a multi-byte sequence starts here
        }
        width += detail::ascii_cell_lanes(chunk);
        index += 8;
      }
    }

    // ASCII tail up to the next multi-byte character (also the whole fast
    // path on big-endian targets).
    while (index < size and std::uint8_t(utf8[index]) < 0x80) {
      auto const byte = std::uint8_t(utf8[index]);
      if ((byte >= 0x20 and byte < 0x7F) or byte == 0x0A) {
        width += 1;
      }
      index += 1;
    }
    if (index >= size) {
      break;
    }

    auto step = detail::cluster_step(utf8 + index, size - index);
    width += std::size_t(std::max(0, step.width));
    index += step.length;
    if (index >= size) {
      break;
    }
    continue;
  }
  return width;
}

// The bytes and terminal cells of the grapheme cluster starting at `index`.
struct Cluster {
  std::size_t length = 0;
  int width = 0;
};

constexpr Cluster cluster_at(std::string_view text, std::size_t index) {
  if (index >= text.size()) {
    return { };
  }
  auto step = detail::cluster_step(text.data() + index, text.size() - index);
  return { step.length, step.width };
}

constexpr std::size_t glyph_width(const std::string &utf8) {
  return glyph_width(utf8.data(), utf8.size());
}
constexpr std::size_t glyph_width(const std::string_view &utf8) {
  return glyph_width(utf8.data(), utf8.size());
}

// Length of the leading run of ASCII bytes (high bit clear), eight bytes per
// SWAR step. The whole 8-byte check is endian-independent (it only tests the
// high bit of every lane), so it runs everywhere.
inline std::size_t ascii_prefix_length(const char *utf8, std::size_t size) noexcept {
  auto index = std::size_t { 0 };
  while (size - index >= 8) {
    auto chunk = std::uint64_t { };
    std::memcpy(&chunk, utf8 + index, sizeof(chunk));
    if (detail::has_high_bit(chunk)) {
      break;
    }
    index += 8;
  }
  while (index < size and std::uint8_t(utf8[index]) < 0x80) {
    index += 1;
  }
  return index;
}

constexpr std::size_t next_c32(const char *utf8, std::size_t size, std::size_t index, char32_t *cp) {
  while (index < size) {
    auto cp_size = mb_to_c32(utf8 + index, size - index, cp);
    if (cp_size < 0) {
      index += 1;
    } else {
      index += cp_size;
      if (not (unicode::is_control(*cp) or unicode::is_combining(*cp))) {
        break;
      }
    }
  }
  return index;
}

constexpr std::size_t prev_c32(const char *utf8, std::size_t size, std::size_t index, char32_t *cp) {
  while (true) {
    if (index == 0) {
      return 0;
    }
    index -= 1;
    auto cp_size = mb_to_c32(&utf8[index], size - index, cp);
    if (cp_size < 0) {
      index -= 1;
    } else {
      index -= cp_size;
      if (not (unicode::is_control(*cp) or unicode::is_combining(*cp))) {
        break;
      }
    }
  }
  return index;
}

// Decodes the next code point from [ws, we).
//   - returns 1 or 2 units consumed, 0 at the end of the range, -2 for a high
//     surrogate at the end;
//   - U+0000 is a code point, not an end marker.
// The range is trusted to be well-formed UTF-16/UTF-32: a lone low surrogate
// is returned as a code point and a malformed pair is masked into the
// supplementary range; neither is diagnosed.
template<typename WChar>
requires (std::is_same_v<WChar, wchar_t> or std::is_same_v<WChar, char16_t>)
constexpr int wc_to_c32(const WChar *ws, const WChar *we, char32_t *c32) {
  if (ws >= we) {
    return 0;
  }

  // UTF32
  if constexpr (sizeof(WChar) == sizeof(char32_t)) {
    *c32 = *ws;
    return 1;
  } else {
    // UTF16
    auto c0 = ws[0];
    if (c0 < 0xD800 or c0 >= 0xDC00) {
      *c32 = c0;
      return 1;
    } else if ((we - ws) >= 2) {
      auto c1 = ws[1];
      *c32 = ((c0 & 0x3FF) << 10) + (c1 & 0x3FF) + 0x10000;
      return 2;
    } else {
      return -2; // incomplete
    }
  }
}

// Encodes [ws, we) into [s, e). The range is trusted to be well-formed (see
// wc_to_c32); the return is the number of bytes written.
//   - a code point that does not fit the destination is skipped;
//   - a code point above U+10FFFF is skipped;
//   - a trailing high surrogate ends the conversion.
template<typename WChar>
requires (std::is_same_v<WChar, wchar_t> or std::is_same_v<WChar, char16_t>)
constexpr size_t to_utf8(const WChar *ws, const WChar *we, char *s, char *e) {
  auto *p = s;
  auto wcount = 0;
  auto cp = char32_t { 0 }; // code point
  while ((wcount = wc_to_c32(ws, we, &cp)) > 0) {
    p += c32_to_mb(cp, p, e);
    ws += wcount;
  }
  return p - s;
}

constexpr std::string to_utf8(const wchar_t *data, size_t size) {
  std::string utf8;
  utf8.resize(4 * size);
  auto utf8_size = to_utf8(data, data + size, utf8.data(), utf8.data() + utf8.size());
  utf8.resize(utf8_size);
  return utf8;
}

constexpr std::string to_utf8(const std::wstring &s) {
  return to_utf8(s.data(), s.length());
}

constexpr std::string to_utf8(wchar_t wc) {
  std::string utf8;
  utf8.resize(4);
  auto utf8_size = to_utf8(&wc, &wc + 1, utf8.data(), utf8.data() + utf8.size());
  utf8.resize(utf8_size);
  return utf8;
}

// One UTF-32 code point to UTF-8 (the wide/UTF-16 overloads above are the
// multi-character variants; this is the single-scalar one the text components
// use when a typed character enters the document). Values above U+10FFFF are
// not representable in UTF-8 and encode to an empty string.
constexpr std::string to_utf8(char32_t code) {
  char bytes[4] = { };
  auto const length = c32_to_mb(code, bytes, bytes + 4);
  return std::string(bytes, length);
}

// A UTF-8 string as its code points, and back. The text components keep their
// content as UTF-8 bytes, so these conversions serve callers that want code
// points; UTF-8 is the storage and the interchange form.
inline std::u32string to_u32(std::string_view const &utf8) {
  std::u32string text;
  text.reserve(utf8.size());
  for (auto i = std::size_t { 0 }; i < utf8.size();) {
    auto code = char32_t { 0 };
    auto const length = mb_to_c32(utf8.data() + i, utf8.size() - i, &code);
    if (length <= 0) {
      // A malformed byte: skip it, as a decoder of a corrupt stream must.
      ++i;
      continue;
    }
    text.push_back(code);
    i += std::size_t(length);
  }
  return text;
}

constexpr std::string to_utf8(std::u32string const &text) {
  std::string utf8;
  utf8.reserve(text.size());
  for (auto code : text) {
    utf8 += to_utf8(code);
  }
  return utf8;
}

constexpr std::wstring from_utf8(const std::string &s) {
  std::wstring ws;
  ws.reserve(s.length());
  auto index = size_t { 0 };
  while (index < s.size()) {
    auto cp = char32_t { 0 }; // code point
    auto cp_len = mb_to_c32(s.data() + index, s.size() - index, &cp);
    if (cp_len > 0) {
      // UTF32
      if constexpr (sizeof(wchar_t) == sizeof(char32_t)) {
        ws += cp;
      } else {
        // UTF16
        if (cp < 0xD800 or (cp > 0xDFFF and cp < 0x10000)) {
          ws += wchar_t(cp);
        } else {
          cp -= 0x010000;
          ws += wchar_t(((cp << 12) >> 22) + 0xD800);
          ws += wchar_t(((cp << 22) >> 22) + 0xDC00);
        }
      }
      index += cp_len;
    } else {
      break;
    }
  }
  return ws;
}

constexpr u8string_view next_token(const u8string &str, size_t &index, char delim) {
  auto from_index = index, to_index = from_index;
  for (; to_index < str.size(); ++to_index) {
    if (str[to_index] == delim) {
      index = to_index + 1;
      return {str.data() + from_index, to_index - from_index};
    }
  }
  index = str.size();
  if (to_index != from_index) {
    return {str.data() + from_index, to_index - from_index};
  } else {
    return {};
  }
}

}
