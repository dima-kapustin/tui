#pragma once

#include <cstddef>
#include <cstdint>

#include <tui++/util/unicode_tables.h>

namespace tui::util::unicode {

constexpr char32_t MAX_UNICODE_CHAR = 0x1F'FFFF;
constexpr size_t UNICODE_CHAR_COUNT = MAX_UNICODE_CHAR + 1;

struct CodePointInterval {
  char32_t from, to; // inclusive
};

enum class WordBreak : uint8_t {
  None,
  ALetter,
  CR,
  Double_Quote,
  Extend,
  ExtendNumLet,
  Format,
  Hebrew_Letter,
  Katakana,
  LF,
  MidLetter,
  MidNum,
  MidNumLet,
  Newline,
  Numeric,
  Regional_Indicator,
  Single_Quote,
  WSegSpace,
  ZWJ,
};

namespace detail {

constexpr size_t BLOCK_BITS = 8;
constexpr size_t BLOCK_SIZE = size_t { 1 } << BLOCK_BITS;
constexpr size_t BLOCK_COUNT = UNICODE_CHAR_COUNT >> BLOCK_BITS;
constexpr size_t MAX_ROWS = 256;

static_assert(UNICODE_CHAR_COUNT % BLOCK_SIZE == 0);
static_assert(MAX_ROWS <= 256); // stage1 stores a row index in a uint8_t
static_assert(sizeof(WORD_BREAK_STAGE1) == BLOCK_COUNT);
static_assert(sizeof(FULL_WIDTH_STAGE1) == BLOCK_COUNT);
static_assert(sizeof(WORD_BREAK_STAGE2) == WORD_BREAK_ROW_COUNT * BLOCK_SIZE);
static_assert(sizeof(FULL_WIDTH_STAGE2) == FULL_WIDTH_ROW_COUNT * (BLOCK_SIZE / 64) * sizeof(uint64_t));
static_assert(WORD_BREAK_ROW_COUNT <= MAX_ROWS);
static_assert(FULL_WIDTH_ROW_COUNT <= MAX_ROWS);

}

// Two-stage tables: the high bits select one of the deduplicated 256-value
// rows and the low 8 bits index it, so a 2 MiB direct map becomes an 8 KiB
// directory plus the unique rows. unicode_tables.h is generated from
// tools/unicode_data.h by tools/gen_unicode_tables.cpp; the tables do not
// depend on a per-TU constexpr build.
constexpr WordBreak word_break(char32_t cp) {
  if (cp < UNICODE_CHAR_COUNT) {
    auto row = detail::WORD_BREAK_STAGE1[cp >> detail::BLOCK_BITS];
    return static_cast<WordBreak>(detail::WORD_BREAK_STAGE2[row * detail::BLOCK_SIZE + (cp & (detail::BLOCK_SIZE - 1))]);
  }
  return WordBreak::None;
}

constexpr bool is_control(char32_t cp) {
  if (cp == 0) {
    return true;
  } else if (cp < 32) {
    return cp != 10;  // 10 => Line feed.
  } else if (cp >= 0x7F and cp < 0xA0) {
    return true;
  }
  return false;
}

constexpr bool is_combining(char32_t cp) {
  return word_break(cp) == WordBreak::Extend;
}

constexpr bool is_full_width(char32_t cp) {
  if (cp < UNICODE_CHAR_COUNT) {
    auto row = detail::FULL_WIDTH_STAGE1[cp >> detail::BLOCK_BITS];
    auto bit = cp & (detail::BLOCK_SIZE - 1);
    return (detail::FULL_WIDTH_STAGE2[row * (detail::BLOCK_SIZE / 64) + bit / 64] >> (bit % 64)) & 1;
  }
  return false;
}

constexpr int glyph_width(char32_t cp) {
  if (is_control(cp)) {
    return -1;
  } else if (is_combining(cp)) {
    return 0;
  } else if (is_full_width(cp)) {
    return 2;
  } else {
    return 1;
  }
}

}
