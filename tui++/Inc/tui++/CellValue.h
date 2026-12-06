#pragma once

#include <any>
#include <compare>
#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace tui {

class CellValue;

namespace detail {

// A type the value type does not already normalize: not arithmetic, not
// text-like and not the value wrapper itself.
template<class T>
inline constexpr bool is_custom_cell_value_v =
    not std::is_arithmetic_v<T> and
    not std::is_convertible_v<T, std::string_view> and
    not std::same_as<std::remove_cvref_t<T>, std::string> and
    not std::same_as<std::remove_cvref_t<T>, std::string_view> and
    not std::same_as<std::remove_cvref_t<T>, std::any> and
    not std::same_as<std::remove_cvref_t<T>, CellValue> and
    std::copy_constructible<T>;

}

// The value of one table cell or tree node: built-ins are normalized (text,
// a flag, an integer or a real), and any other copyable type is stored as-is
// in an any. A custom type gets its text, parsing, order and equality from the
// column's CellFormat; formatting and comparison here cover the built-ins.
class CellValue {
public:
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
  template<std::floating_point T>
  requires (not std::same_as<T, double>)
  CellValue(T value) :
      storage(double(value)) {
  }
  CellValue(double value) :
      storage(value) {
  }
  // A value already erased by the caller. A built-in stored type still uses
  // the built-in comparison; a custom value has no recorded equality, so it
  // compares unequal even to another of its own type. A typed model should
  // build the value through the typed constructor.
  explicit CellValue(std::any value) :
      storage(std::move(value)) {
  }
  template<class T>
  requires (detail::is_custom_cell_value_v<T> and std::equality_comparable<T>)
  CellValue(T value) :
      storage(std::move(value)),
      equals(&equal_values<T>) {
  }
  template<class T>
  requires (detail::is_custom_cell_value_v<T> and not std::equality_comparable<T>)
  CellValue(T value) :
      storage(std::move(value)) {
  }

  // Built-ins compare by type and value; a custom value compares through the
  // equality recorded when it was constructed. A custom value built from
  // std::any has no recorded equality and compares unequal.
  bool operator==(CellValue const &other) const;

  bool empty() const {
    return not this->storage.has_value();
  }

  template<typename T>
  T const *get_if() const {
    return std::any_cast<T>(&this->storage);
  }

private:
  template<class T>
  static bool equal_values(std::any const &left, std::any const &right) {
    return std::any_cast<T const &>(left) == std::any_cast<T const &>(right);
  }

  std::any storage;
  bool (*equals)(std::any const &, std::any const &) = nullptr;
};

// The value a missing cell reads as.
inline CellValue const &empty_cell_value() {
  static CellValue const value;
  return value;
}

// Writes the text a built-in value shows into `out`: empty for no value,
// "true"/"false" for a flag, decimal integers, the shortest round-tripping
// real and the string verbatim. A custom value has no text without a
// CellFormat. Cell data is program data and never goes through Messages.
void format_cell_value(CellValue const &value, std::string &out);

// The value a text edit produces. A built-in value keeps its type when the
// text parses as that type, so editing "42" in an integer cell does not demote
// the cell to text; anything else (and a custom value) becomes text, which a
// CellFormat parses for a custom column.
CellValue parse_cell_value(std::string_view text, CellValue const &current);

// Orders built-in values for a stable sort: no value first, then flags,
// numbers and text; integers and reals compare numerically with each other,
// NaN before every number. A custom value needs the column's CellFormat order
// and compares equal here.
std::strong_ordering compare_cell_values(CellValue const &left, CellValue const &right);

}
