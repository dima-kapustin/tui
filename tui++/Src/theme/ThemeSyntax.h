#pragma once

#include <cctype>
#include <functional>
#include <string>
#include <string_view>

namespace tui::theme_syntax {

inline std::string_view trim(std::string_view text) {
  while (not text.empty() and std::isspace(static_cast<unsigned char>(text.front()))) {
    text.remove_prefix(1);
  }
  while (not text.empty() and std::isspace(static_cast<unsigned char>(text.back()))) {
    text.remove_suffix(1);
  }
  return text;
}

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

// The value types a top-level `Name: Type { ... }` declaration may name. The
// name after the colon is a type, not an inherited block.
inline bool is_value_type(std::string_view name) {
  return name == "Font" or name == "Shadow" or name == "Border" or name == "Margin" or
      name == "Insets" or name == "Color";
}

// The block a `Name: descriptor { ... }` header inherits, as Theme resolves it:
// a sibling block in the header's own scope when one exists, else the
// descriptor as a root path. `has_path` is the same test the theme applies to
// its property map.
inline std::string resolve_base(std::string_view derived, std::string_view descriptor, std::function<bool(std::string_view)> const &has_path) {
  if (auto dot = derived.rfind('.'); dot != std::string_view::npos) {
    auto sibling = std::string(derived.substr(0, dot + 1)) + std::string(descriptor);
    if (has_path(sibling)) {
      return sibling;
    }
  }
  return std::string(descriptor);
}

}
