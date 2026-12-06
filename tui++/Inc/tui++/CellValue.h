#pragma once

#include <compare>
#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

namespace tui {

// The value of one table cell or tree node: no value, a flag, an integer, a
// real number or text. A closed set keeps formatting, comparison and the
// model's text conversion in one place: a program with another type stores
// its text, and a typed model maps the text back, rather than extending the
// value with a type the toolkit cannot display or sort.
class CellValue {
public:
  using Storage = std::variant<std::monostate, bool, int64_t, double, std::string>;

  CellValue() = default;
  // A literal reads as text: without this constructor the string's standard
  // conversion to bool would win over the user-defined one to std::string.
  CellValue(char const *text) :
      storage(std::string(text ? text : "")) {
  }
  CellValue(std::string text) :
      storage(std::move(text)) {
  }
  CellValue(std::string_view text) :
      storage(std::string(text)) {
  }
  CellValue(bool value) :
      storage(value) {
  }
  template<std::integral T>
  requires (not std::same_as<T, bool>)
  CellValue(T value) :
      storage(int64_t(value)) {
  }
  CellValue(double value) :
      storage(value) {
  }

  bool operator==(CellValue const &) const = default;

  bool empty() const {
    return std::holds_alternative<std::monostate>(this->storage);
  }

  template<typename T>
  T const *get_if() const {
    return std::get_if<T>(&this->storage);
  }

private:
  Storage storage;

  friend std::strong_ordering compare_cell_values(CellValue const &left, CellValue const &right);
};

// The text a cell shows: empty for no value, "true"/"false" for a flag,
// decimal integers, the shortest round-tripping real and the string verbatim.
// Cell data is program data and never goes through Messages.
std::string format_cell_value(CellValue const &value);

// The value a text edit produces. A typed value keeps its type when the text
// parses as that type, so editing "42" in an integer cell does not demote the
// cell to text; anything else becomes text.
CellValue parse_cell_value(std::string const &text, CellValue const &current);

// Orders values for a stable sort: no value first, then flags, numbers and
// text; integers and reals compare numerically with each other, NaN before
// every number, and two different alternatives otherwise follow the
// declaration order. The result is a total order, so a mixed column sorts the
// same way on every run.
std::strong_ordering compare_cell_values(CellValue const &left, CellValue const &right);

}
