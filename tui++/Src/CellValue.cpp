#include <tui++/CellValue.h>

#include <charconv>
#include <cmath>
#include <format>
#include <system_error>

namespace tui {

namespace {

template<typename T>
bool parse_number(std::string const &text, T &value) {
  auto first = text.data();
  auto last = first + text.size();
  auto result = std::from_chars(first, last, value);
  return result.ec == std::errc { } and result.ptr == last;
}

bool is_numeric(size_t index) {
  return index == 2 or index == 3;
}

std::strong_ordering compare_reals(double left, double right) {
  auto left_nan = std::isnan(left);
  auto right_nan = std::isnan(right);
  if (left_nan or right_nan) {
    return left_nan == right_nan ? std::strong_ordering::equal : (left_nan ? std::strong_ordering::less : std::strong_ordering::greater);
  }
  return left < right ? std::strong_ordering::less : left > right ? std::strong_ordering::greater : std::strong_ordering::equal;
}

}

std::string format_cell_value(CellValue const &value) {
  if (value.empty()) {
    return { };
  }
  if (auto flag = value.get_if<bool>()) {
    return *flag ? "true" : "false";
  }
  if (auto number = value.get_if<int64_t>()) {
    return std::format("{}", *number);
  }
  if (auto number = value.get_if<double>()) {
    return std::format("{}", *number);
  }
  return *value.get_if<std::string>();
}

CellValue parse_cell_value(std::string const &text, CellValue const &current) {
  if (current.get_if<bool>()) {
    if (text == "true") {
      return true;
    }
    if (text == "false") {
      return false;
    }
  } else if (current.get_if<int64_t>()) {
    auto value = int64_t { };
    if (parse_number(text, value)) {
      return value;
    }
  } else if (current.get_if<double>()) {
    auto value = double { };
    if (parse_number(text, value)) {
      return value;
    }
  }
  return text;
}

std::strong_ordering compare_cell_values(CellValue const &left, CellValue const &right) {
  auto const &a = left.storage;
  auto const &b = right.storage;
  auto left_index = a.index();
  auto right_index = b.index();

  if (left_index != right_index) {
    if (is_numeric(left_index) and is_numeric(right_index)) {
      if (auto real = std::get_if<double>(&b)) {
        if (std::isnan(*real)) {
          return std::strong_ordering::greater;
        }
      }
      if (auto real = std::get_if<double>(&a)) {
        if (std::isnan(*real)) {
          return std::strong_ordering::less;
        }
      }
      auto left_number = left_index == 2 ? (long double) std::get<int64_t>(a) : (long double) std::get<double>(a);
      auto right_number = right_index == 2 ? (long double) std::get<int64_t>(b) : (long double) std::get<double>(b);
      return left_number < right_number ? std::strong_ordering::less : left_number > right_number ? std::strong_ordering::greater : std::strong_ordering::equal;
    }
    return left_index <=> right_index;
  }

  switch (left_index) {
  case 1:
    return std::get<bool>(a) <=> std::get<bool>(b);
  case 2:
    return std::get<int64_t>(a) <=> std::get<int64_t>(b);
  case 3:
    return compare_reals(std::get<double>(a), std::get<double>(b));
  case 4:
    return std::get<std::string>(a) <=> std::get<std::string>(b);
  default:
    return std::strong_ordering::equal;
  }
}

}
