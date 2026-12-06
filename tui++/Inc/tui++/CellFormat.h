#pragma once

#include <tui++/CellValue.h>

#include <compare>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace tui {

// The text, parsing, order and equality of one column's values. A default
// format uses the built-in CellValue behavior; a model with a custom type sets
// the callbacks it needs. The format is model-owned: a reference returned by
// TableModel::get_column_format() stays valid until the model replaces that
// column's format or is destroyed.
struct CellFormat {
  std::function<void(CellValue const &, std::string &)> text;
  std::function<CellValue(std::string_view, CellValue const &)> value;
  std::function<std::strong_ordering(CellValue const &, CellValue const &)> order;
  std::function<bool(CellValue const &, CellValue const &)> same;

  // Writes the text of `input` into `out`, reusing its capacity.
  void format_text(CellValue const &input, std::string &out) const {
    out.clear();
    if (this->text) {
      this->text(input, out);
    } else {
      format_cell_value(input, out);
    }
  }

  CellValue get_value(std::string_view input, CellValue const &current) const {
    return this->value ? this->value(input, current) : parse_cell_value(input, current);
  }

  std::strong_ordering compare(CellValue const &left, CellValue const &right) const {
    return this->order ? this->order(left, right) : compare_cell_values(left, right);
  }

  bool is_equal(CellValue const &left, CellValue const &right) const {
    return this->same ? this->same(left, right) : left == right;
  }
};

inline CellFormat const &default_cell_format() {
  static auto const format = CellFormat { };
  return format;
}

// Adapts typed callbacks to the erased format: text(T const&, std::string&),
// parse(text) -> optional<T> (a failed parse keeps the current value) and
// order(T, T). T must be a custom value type: the built-in types already have
// their text, parsing and order, and a built-in T would never match
// CellValue's normalized storage. `order` and `same` must not change the
// model: a sort compares values the model lent it.
template<class T, class Text, class Parse, class Order>
requires (detail::is_custom_cell_value_v<T>)
CellFormat cell_format_of(Text text, Parse parse, Order order) {
  return CellFormat {
    .text = [text = std::move(text)](CellValue const &input, std::string &out) {
      if (auto typed = input.get_if<T>()) {
        std::invoke(text, *typed, out);
      }
    },
    .value = [parse = std::move(parse)](std::string_view input, CellValue const &current) {
      if (auto typed = std::invoke(parse, input)) {
        return CellValue { std::move(*typed) };
      }
      return current;
    },
    .order = [order = std::move(order)](CellValue const &left, CellValue const &right) {
      auto left_typed = left.get_if<T>();
      auto right_typed = right.get_if<T>();
      if (left_typed and right_typed) {
        return std::invoke(order, *left_typed, *right_typed);
      }
      // A T value sits after empty and before any other value, so a stray
      // value of another type cannot be equivalent to every T value (which
      // would break the strict weak ordering a stable sort requires).
      auto rank = [](bool typed, CellValue const &value) {
        return typed ? 1 : (value.empty() ? 0 : 2);
      };
      auto left_rank = rank(left_typed != nullptr, left);
      auto right_rank = rank(right_typed != nullptr, right);
      if (left_rank != right_rank) {
        return left_rank <=> right_rank;
      }
      return compare_cell_values(left, right);
    },
  };
}

}
