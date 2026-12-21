#include "ThemeFiles.h"

#include <algorithm>

namespace tui::demo {

std::filesystem::path find_theme_dir(std::string const &backend) {
  auto dir = std::filesystem::current_path();
  for (;;) {
    auto candidate = dir / ".tui" / "laf" / backend;
    if (std::filesystem::is_directory(candidate)) {
      return candidate;
    }
    if (not dir.has_parent_path() or dir == dir.parent_path()) {
      break;
    }
    dir = dir.parent_path();
  }
  return { };
}

std::vector<std::string> list_themes(std::filesystem::path const &dir) {
  auto names = std::vector<std::string> { };
  if (dir.empty()) {
    return names;
  }
  auto error = std::error_code { };
  for (auto const &entry : std::filesystem::directory_iterator(dir, error)) {
    if (entry.is_regular_file() and entry.path().extension() == ".tui") {
      names.emplace_back(entry.path().stem().string());
    }
  }
  std::ranges::sort(names);
  return names;
}

std::string theme_path(std::string const &name, std::string const &backend) {
  auto dir = find_theme_dir(backend);
  if (dir.empty()) {
    return { };
  }
  auto path = dir / (name + ".tui");
  return std::filesystem::is_regular_file(path) ? path.string() : std::string { };
}

}
