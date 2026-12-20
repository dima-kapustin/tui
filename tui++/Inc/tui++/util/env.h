#pragma once

// The process environment, read by the terminal detection and the TUI_*
// diagnostics. MSVC marks the POSIX CRT forms deprecated; use its checked
// counterparts there. clang-cl defines _MSC_VER; MinGW and POSIX keep the
// standard calls.

#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string>

namespace tui::util {

// The value of `name` in the process environment, or std::nullopt when the
// variable is unset. An empty value is still a value.
inline auto get_env(char const *name) -> std::optional<std::string> {
#if defined(_MSC_VER)
  auto *value = static_cast<char *>(nullptr);
  auto size = std::size_t { 0 };
  if (_dupenv_s(&value, &size, name) != 0 or value == nullptr) {
    return std::nullopt;
  }
  auto result = std::string { value };
  std::free(value);
  return result;
#else
  auto const *value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string { value };
#endif
}

}
