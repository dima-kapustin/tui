#include <tui++/Stroke.h>

namespace tui {

std::optional<Stroke> parse_stroke(std::string_view name) {
  if (name == "LIGHT") {
    return Stroke::LIGHT;
  }
  if (name == "HEAVY") {
    return Stroke::HEAVY;
  }
  if (name == "DOUBLE") {
    return Stroke::DOUBLE;
  }
  if (name == "DASHED") {
    return Stroke::DASHED;
  }
  if (name == "BOLD") {
    return Stroke::BOLD;
  }
  return std::nullopt;
}

}
