#pragma once

#include <tui++/Color.h>

#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace editor {

inline bool is_hex_color(std::string_view text) {
  if (text.size() != 7 or text.front() != '#') {
    return false;
  }
  for (auto c : text.substr(1)) {
    if (not std::isxdigit(static_cast<unsigned char>(c))) {
      return false;
    }
  }
  return true;
}

inline unsigned hex_digit(char c) {
  if (c >= '0' and c <= '9') {
    return unsigned(c - '0');
  }
  if (c >= 'a' and c <= 'f') {
    return unsigned(c - 'a' + 10);
  }
  return unsigned(c - 'A' + 10);
}

inline tui::Color parse_hex_color(std::string_view text, tui::Color fallback = { 255, 255, 255 }) {
  if (not is_hex_color(text)) {
    return fallback;
  }
  return tui::Color {
      std::uint8_t(hex_digit(text[1]) * 16 + hex_digit(text[2])),
      std::uint8_t(hex_digit(text[3]) * 16 + hex_digit(text[4])),
      std::uint8_t(hex_digit(text[5]) * 16 + hex_digit(text[6])) };
}

inline std::string color_hex(tui::Color const &color) {
  char buffer[8];
  std::snprintf(buffer, sizeof buffer, "#%02X%02X%02X", unsigned(color.red()), unsigned(color.green()), unsigned(color.blue()));
  return buffer;
}

inline bool is_bool_value(std::string_view text) {
  return text == "true" or text == "false";
}

// A block that holds the fields of one structured value, not a component of
// its own. Its rows preview the component that owns it.
inline bool is_value_block(std::string_view name) {
  return name == "Font" or name == "Margin" or name == "Insets" or name == "Shadow" or
      name == "Border" or name == "Grid" or name == "Vertical" or name == "Horizontal" or
      name == "Offset" or name == "QuoteBar" or name == "Divider";
}

inline bool is_enum_key(std::string_view name) {
  return name == "Style" or name == "Stroke" or name == "Underline" or name == "CaretForm";
}

inline std::vector<std::string> enum_choices(std::string_view name, std::string_view current) {
  auto values = std::vector<std::string> { };
  if (name == "Style") {
    values = { "PLAIN", "BOLD", "ITALIC", "BOLD_ITALIC" };
  } else if (name == "Stroke") {
    values = { "NONE", "LIGHT", "HEAVY", "DOUBLE", "DASHED", "BOLD" };
  } else if (name == "Underline") {
    values = { "NONE", "SINGLE", "DOUBLE" };
  } else if (name == "CaretForm") {
    values = { "BLOCK", "UNDERLINE" };
  }
  // A value the file spells differently stays selectable instead of being
  // silently replaced by the first choice.
  if (not current.empty()) {
    auto found = false;
    for (auto const &value : values) {
      found = found or value == current;
    }
    if (not found) {
      values.insert(values.begin(), std::string(current));
    }
  }
  return values;
}

}
