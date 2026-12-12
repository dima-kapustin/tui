#pragma once

#include <tui++/Color.h>
#include <tui++/theme/BorderType.h>

#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <optional>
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

// A name a declaration or a property key may use, as the theme parser reads
// one: a leading letter or underscore, then letters, digits, underscores and
// dots.
inline bool is_identifier(std::string_view text) {
  if (text.empty() or not (std::isalpha(static_cast<unsigned char>(text.front())) or text.front() == '_')) {
    return false;
  }
  for (auto c : text) {
    if (not (std::isalnum(static_cast<unsigned char>(c)) or c == '_' or c == '.')) {
      return false;
    }
  }
  return true;
}

inline std::string trim_text(std::string text) {
  while (not text.empty() and std::isspace(static_cast<unsigned char>(text.front()))) {
    text.erase(text.begin());
  }
  while (not text.empty() and std::isspace(static_cast<unsigned char>(text.back()))) {
    text.pop_back();
  }
  return text;
}

// A block that holds the fields of one structured value, not a component of
// its own. Its rows preview the component that owns it.
inline bool is_value_block(std::string_view name) {
  return name == "Font" or name == "Margin" or name == "Insets" or name == "Shadow" or
      name == "Border" or name == "Grid" or name == "Vertical" or name == "Horizontal" or
      name == "Offset" or name == "QuoteBar" or name == "Divider";
}

// A name the parser would read as a type or class, not as a declaration's own
// name.
inline bool is_reserved_declaration_name(std::string_view name) {
  return tui::theme::is_border_type(name) or is_value_block(name) or name == "Color";
}

// The components whose blocks the themes style. A component on this list
// inherits only from the base component_base names; a type outside it is the
// program's own and may name any base it likes.
inline bool is_known_component(std::string_view name) {
  static constexpr std::string_view names[] = {
      "Button", "CheckBox", "ComboBox", "Dialog", "DropDownButton", "Frame", "Heading1", "Heading2",
      "Heading3", "Heading4", "Heading5", "Heading6", "Image", "List", "Menu", "MenuBar", "MenuItem",
      "MarkdownView", "Panel", "Popup", "PopupMenu", "PopupMenuSeparator", "RadioButton", "ScrollBar",
      "ScrollPane", "SplitPane", "Switch", "Table", "TextArea", "TextField", "ToggleButton", "ToolTip",
      "Tree", "TreeTable", "Viewport" };
  for (auto const &candidate : names) {
    if (candidate == name) {
      return true;
    }
  }
  return false;
}

// The component a known component's block may inherit, when one exists: its
// superclass in Swing, whose themed parts carry over (a radio button is a
// toggle button, a menu is a menu item, a table's tree variant is a table).
// A known component with no entry has no base to inherit.
inline std::optional<std::string_view> component_base(std::string_view name) {
  if (name == "RadioButton" or name == "CheckBox" or name == "Switch") {
    return "ToggleButton";
  }
  if (name == "DropDownButton") {
    return "Button";
  }
  if (name == "Menu") {
    return "MenuItem";
  }
  if (name == "TreeTable") {
    return "Table";
  }
  if (name == "Popup") {
    return "PopupMenu";
  }
  return std::nullopt;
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
