#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace tui::demo {

// The nearest `.tui/laf/<backend>` directory above the working directory.
std::filesystem::path find_theme_dir(std::string const &backend);

// The theme names a directory holds, without the `.tui` suffix.
std::vector<std::string> list_themes(std::filesystem::path const &dir);

// `<dir>/<name>.tui` when it is a regular file, empty otherwise.
std::string theme_path(std::string const &name, std::string const &backend);

}
