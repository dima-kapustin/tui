// Exercises the cell value: the text each alternative shows, the value a text
// edit produces, equality, the total order the table's sort uses, and the
// custom type a column format covers.
#include <tui++/CellFormat.h>
#include <tui++/CellValue.h>

#include <algorithm>
#include <charconv>
#include <compare>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

using namespace tui;

// A value the built-in alternatives do not cover: a column format supplies its
// text, parsing and order.
struct Money {
  int64_t cents = 0;

  bool operator==(Money const &) const = default;
  auto operator<=>(Money const &) const = default;
};

struct Other {
  int value = 0;

  bool operator==(Other const &) const = default;
};

static void money_text(Money const &money, std::string &out) {
  auto cents = money.cents < 0 ? -money.cents : money.cents;
  auto fraction = std::to_string(cents % 100);
  if (money.cents < 0) {
    out += '-';
  }
  out += std::to_string(cents / 100);
  out += '.';
  if (fraction.size() < 2) {
    out += '0';
  }
  out += fraction;
}

static std::optional<Money> parse_money(std::string_view text) {
  auto begin = text.data();
  auto end = begin + text.size();
  auto negative = begin != end and *begin == '-';
  if (negative) {
    ++begin;
  }
  auto dollars = int64_t { };
  auto whole = std::from_chars(begin, end, dollars);
  if (whole.ec != std::errc { } or whole.ptr == end or *whole.ptr != '.' or end - whole.ptr != 3) {
    return std::nullopt;
  }
  auto cents = int64_t { };
  auto fraction = std::from_chars(whole.ptr + 1, end, cents);
  if (fraction.ec != std::errc { } or fraction.ptr != end) {
    return std::nullopt;
  }
  return Money { (negative ? -1 : 1) * (dollars * 100 + cents) };
}

static std::string format_text(CellValue const &value) {
  auto text = std::string { };
  format_cell_value(value, text);
  return text;
}

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

void test_CellValue() {
  // ---- formatting: each alternative's display text ----
  CHECK(format_text(CellValue { }).empty());
  CHECK(format_text(CellValue { std::string { } }).empty());
  CHECK(format_text(CellValue { true }) == "true");
  CHECK(format_text(CellValue { false }) == "false");
  CHECK(format_text(CellValue { int64_t { 0 } }) == "0");
  CHECK(format_text(CellValue { int64_t { -42 } }) == "-42");
  CHECK(format_text(CellValue { 2.5 }) == "2.5");
  CHECK(format_text(CellValue { -0.5 }) == "-0.5");
  CHECK(format_text(CellValue { 1.0 }) == "1");
  CHECK(format_text(CellValue { "text" }) == "text");

  // ---- equality: both the alternative and its value must match ----
  CHECK((CellValue { } == CellValue { }));
  CHECK((CellValue { true } == CellValue { true }));
  CHECK((CellValue { false } != CellValue { true }));
  CHECK((CellValue { 42 } == CellValue { 42 }));
  CHECK((CellValue { 42 } != CellValue { 43 }));
  CHECK((CellValue { 2.5 } == CellValue { 2.5 }));
  CHECK((CellValue { "text" } == CellValue { std::string { "text" } }));
  CHECK((CellValue { } != CellValue { false }));
  CHECK((CellValue { 42 } != CellValue { "42" }));
  CHECK((CellValue { 42 } != CellValue { 42.0 })); // the alternative, not just the number, differs

  // ---- parse_cell_value: a typed cell keeps its alternative when the text parses ----
  auto const integer = CellValue { int64_t { 7 } };
  auto parsed_integer = parse_cell_value("42", integer);
  CHECK(parsed_integer.get_if<int64_t>() != nullptr);
  CHECK(*parsed_integer.get_if<int64_t>() == 42);
  CHECK((parse_cell_value("-7", integer) == CellValue { int64_t { -7 } }));
  CHECK((parse_cell_value("abc", integer) == CellValue { "abc" }));
  CHECK((parse_cell_value("42x", integer) == CellValue { "42x" }));
  CHECK((parse_cell_value(" 42", integer) == CellValue { " 42" }));

  CHECK((parse_cell_value("false", CellValue { true }) == CellValue { false }));
  CHECK((parse_cell_value("true", CellValue { false }) == CellValue { true }));
  CHECK((parse_cell_value("0", CellValue { true }) == CellValue { "0" }));

  CHECK((parse_cell_value("2.25", CellValue { 1.5 }) == CellValue { 2.25 }));
  CHECK((parse_cell_value("abc", CellValue { 1.5 }) == CellValue { "abc" }));
  CHECK((parse_cell_value("42", CellValue { "7" }) == CellValue { "42" })); // text stays text
  CHECK((parse_cell_value("42", CellValue { }) == CellValue { "42" }));      // empty keeps no type

  // ---- compare_cell_values: a total order with numbers compared numerically ----
  auto less = [](CellValue const &left, CellValue const &right) {
    return compare_cell_values(left, right) == std::strong_ordering::less;
  };
  auto equal = [](CellValue const &left, CellValue const &right) {
    return compare_cell_values(left, right) == std::strong_ordering::equal;
  };

  // Integers are numeric, not lexicographic ("2" < "10" as text).
  CHECK(less(CellValue { int64_t { 2 } }, CellValue { int64_t { 10 } }));
  CHECK(less(CellValue { int64_t { -10 } }, CellValue { int64_t { -2 } }));
  CHECK(equal(CellValue { int64_t { 2 } }, CellValue { int64_t { 2 } }));

  // Doubles compare as reals.
  CHECK(less(CellValue { 1.5 }, CellValue { 2.5 }));
  CHECK(less(CellValue { -2.5 }, CellValue { -1.5 }));

  // Integers and reals share one numeric order.
  CHECK(less(CellValue { int64_t { 2 } }, CellValue { 2.5 }));
  CHECK(less(CellValue { 2.5 }, CellValue { int64_t { 3 } }));
  CHECK(equal(CellValue { int64_t { 2 } }, CellValue { 2.0 }));

  // No value sorts first, flags before numbers and text after numbers.
  CHECK(less(CellValue { }, CellValue { false }));
  CHECK(less(CellValue { }, CellValue { int64_t { -100 } }));
  CHECK(less(CellValue { }, CellValue { -1.5 }));
  CHECK(less(CellValue { }, CellValue { "a" }));
  CHECK(equal(CellValue { }, CellValue { }));
  CHECK(less(CellValue { true }, CellValue { int64_t { -100 } }));
  CHECK(less(CellValue { true }, CellValue { -1.5 }));
  CHECK(less(CellValue { int64_t { 1000 } }, CellValue { "a" }));
  CHECK(less(CellValue { 1e9 }, CellValue { "a" }));
  CHECK(less(CellValue { false }, CellValue { true }));
  CHECK(less(CellValue { "a" }, CellValue { "b" }));

  // NaN sorts before every number, including another NaN (which is equal).
  auto nan = CellValue { std::numeric_limits<double>::quiet_NaN() };
  CHECK(less(nan, CellValue { int64_t { -1000 } }));
  CHECK(less(nan, CellValue { -1e300 }));
  CHECK(equal(nan, CellValue { std::numeric_limits<double>::quiet_NaN() }));
  CHECK(not less(CellValue { int64_t { 0 } }, nan));

  // A mixed column sorts deterministically: no value, flags, numbers, text.
  auto mixed = std::vector<CellValue> {
      CellValue { "b" },
      0.5,
      true,
      CellValue { },
      int64_t { -1 },
      CellValue { "a" },
      false,
      int64_t { 2 },
  };
  std::sort(mixed.begin(), mixed.end(), [](CellValue const &left, CellValue const &right) {
    return compare_cell_values(left, right) == std::strong_ordering::less;
  });
  CHECK((mixed == std::vector<CellValue> {
      CellValue { },
      false,
      true,
      int64_t { -1 },
      0.5,
      int64_t { 2 },
      CellValue { "a" },
      CellValue { "b" },
  }));

  // ---- a custom value: stored as-is, with equality from its own type ----
  auto money = CellValue { Money { 125 } };
  CHECK(money.get_if<Money>() != nullptr);
  CHECK(money.get_if<Money>()->cents == 125);
  CHECK((money == CellValue { Money { 125 } }));
  CHECK((money != CellValue { Money { 126 } }));

  // The built-in formatter leaves a custom value to its format, which supplies
  // the text, parsing and order of the column.
  CHECK(format_text(money).empty());
  CHECK(not parse_money("bad"));
  CHECK((parse_money("1.25") == Money { 125 }));

  auto const money_format = cell_format_of<Money>(money_text, parse_money, std::compare_three_way { });
  auto money_display = std::string { "stale" };
  money_format.format_text(money, money_display);
  CHECK(money_display == "1.25");

  auto const current = CellValue { Money { 0 } };
  CHECK((money_format.get_value("1.25", current) == CellValue { Money { 125 } }));
  CHECK((money_format.get_value("bad", current) == current));
  CHECK(money_format.compare(CellValue { Money { -100 } }, money) == std::strong_ordering::less);
  CHECK(money_format.is_equal(money, CellValue { Money { 125 } }));
  CHECK(not money_format.is_equal(money, CellValue { Money { 126 } }));

  // A value of another custom type is ordered before Money, not equivalent to
  // every Money value: the fallback must stay a strict weak ordering.
  auto other = CellValue { Other { 1 } };
  CHECK(money_format.compare(CellValue { }, money) == std::strong_ordering::less);
  CHECK(money_format.compare(money, other) == std::strong_ordering::less);
  CHECK(money_format.compare(other, money) == std::strong_ordering::greater);
  CHECK(money_format.compare(other, CellValue { Other { 2 } }) == std::strong_ordering::equal);
}
