#include <tui++/CellValue.h>

#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <system_error>

namespace tui {

namespace {

template<typename T>
bool parse_number(std::string_view text, T &value) {
  if (text.empty()) {
    return false;
  }
  auto first = text.data();
  auto last = first + text.size();
  auto result = std::from_chars(first, last, value);
  return result.ec == std::errc { } and result.ptr == last;
}

int rank(CellValue const &value) {
  if (value.empty()) {
    return 0;
  }
  if (value.get_if<bool>()) {
    return 1;
  }
  if (value.get_if<int64_t>() or value.get_if<double>()) {
    return 2;
  }
  if (value.get_if<std::string>()) {
    return 3;
  }
  return 4; // custom: the column's CellFormat supplies the order
}

std::strong_ordering compare_reals(double left, double right) {
  auto left_nan = std::isnan(left);
  auto right_nan = std::isnan(right);
  if (left_nan or right_nan) {
    return left_nan == right_nan ? std::strong_ordering::equal : (left_nan ? std::strong_ordering::less : std::strong_ordering::greater);
  }
  return left < right ? std::strong_ordering::less : left > right ? std::strong_ordering::greater : std::strong_ordering::equal;
}

std::strong_ordering compare_real_int(double left, int64_t right) {
  if (std::isnan(left)) {
    return std::strong_ordering::less;
  }
  auto right_real = (long double) right;
  return (long double) left < right_real ? std::strong_ordering::less : (long double) left > right_real ? std::strong_ordering::greater : std::strong_ordering::equal;
}

std::strong_ordering compare_int_real(int64_t left, double right) {
  if (std::isnan(right)) {
    return std::strong_ordering::greater;
  }
  auto left_real = (long double) left;
  return left_real < (long double) right ? std::strong_ordering::less : left_real > (long double) right ? std::strong_ordering::greater : std::strong_ordering::equal;
}

}

bool CellValue::operator==(CellValue const &other) const {
  if (empty() or other.empty()) {
    return empty() and other.empty();
  }
  if (this->storage.type() != other.storage.type()) {
    return false;
  }
  if (this->equals or other.equals) {
    auto equals = this->equals ? this->equals : other.equals;
    return equals(this->storage, other.storage);
  }
  if (auto flag = get_if<bool>()) {
    return *flag == *other.get_if<bool>();
  }
  if (auto number = get_if<int64_t>()) {
    return *number == *other.get_if<int64_t>();
  }
  if (auto number = get_if<double>()) {
    return *number == *other.get_if<double>();
  }
  if (auto text = get_if<std::string>()) {
    return *text == *other.get_if<std::string>();
  }
  return false;
}

void format_cell_value(CellValue const &value, std::string &out) {
  out.clear();
  if (value.empty()) {
    return;
  }
  if (auto text = value.get_if<std::string>()) {
    out += *text;
    return;
  }
  if (auto flag = value.get_if<bool>()) {
    out += *flag ? "true" : "false";
    return;
  }
  if (auto number = value.get_if<int64_t>()) {
    std::format_to(std::back_inserter(out), "{}", *number);
    return;
  }
  if (auto number = value.get_if<double>()) {
    std::format_to(std::back_inserter(out), "{}", *number);
  }
}

CellValue parse_cell_value(std::string_view text, CellValue const &current) {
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
  auto left_rank = rank(left);
  auto right_rank = rank(right);
  if (left_rank != right_rank) {
    return left_rank <=> right_rank;
  }

  switch (left_rank) {
  case 1:
    return *left.get_if<bool>() <=> *right.get_if<bool>();
  case 2: {
    auto left_real = left.get_if<double>();
    auto right_real = right.get_if<double>();
    if (left_real and right_real) {
      return compare_reals(*left_real, *right_real);
    }
    if (left_real) {
      return compare_real_int(*left_real, *right.get_if<int64_t>());
    }
    if (right_real) {
      return compare_int_real(*left.get_if<int64_t>(), *right_real);
    }
    return *left.get_if<int64_t>() <=> *right.get_if<int64_t>();
  }
  case 3:
    return *left.get_if<std::string>() <=> *right.get_if<std::string>();
  default:
    return std::strong_ordering::equal;
  }
}

}
