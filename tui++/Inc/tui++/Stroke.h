#pragma once

#include <optional>
#include <string_view>

namespace tui {

enum class Stroke {
  LIGHT,
  HEAVY,
  DOUBLE,
  DASHED,
  BOLD,
};

// Parses one theme stroke name, or returns nothing for an unknown name.
std::optional<Stroke> parse_stroke(std::string_view name);

}
