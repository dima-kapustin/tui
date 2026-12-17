// The DiagramView theme block: every example theme file carries the keys, the
// palette matches across the text and sixel themes of one look, and a
// stylesheet can nest the block under MarkdownView for one document view.
#include <tui++/Color.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/text/TextTheme.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

std::string find_theme_file(std::string const &name, std::string const &backend = "text") {
  // The example themes sit at .tui/laf/<backend> above the build directory;
  // the walk matches test_Theme's lookup.
  for (auto dir = std::filesystem::current_path();;) {
    auto candidate = dir / ".tui" / "laf" / backend / (name + ".tui");
    if (std::filesystem::is_regular_file(candidate)) {
      return candidate.string();
    }
    if (not dir.has_parent_path() or dir == dir.parent_path()) {
      break;
    }
    dir = dir.parent_path();
  }
  return { };
}

}

void test_MermaidTheme() {
  std::fprintf(stderr, "test_MermaidTheme: diagram theme keys in the example themes\n");
  auto const keys = std::array<std::string_view, 33> {
      "DiagramView.Box.BorderColor", "DiagramView.Line.Color", "DiagramView.Grid.Color", "DiagramView.Axis.Color",
      "DiagramView.Pie.BorderColor",
      "DiagramView.Frame.BorderColor",
      "DiagramView.Frame.TitleBackgroundColor", "DiagramView.Lifeline.Color",
      "DiagramView.Note.BorderColor", "DiagramView.Note.BackgroundColor",
      "DiagramView.Activation.BackgroundColor", "DiagramView.Activation.BorderColor",
      "DiagramView.Bar.Color", "DiagramView.Bar.SecondaryColor",
      "DiagramView.PaletteColor1", "DiagramView.PaletteColor2", "DiagramView.PaletteColor3", "DiagramView.PaletteColor4",
      "DiagramView.PaletteColor5", "DiagramView.PaletteColor6", "DiagramView.PaletteColor7", "DiagramView.PaletteColor8",
      "GraphView.Cluster.BackgroundColor", "GraphView.Cluster.BorderColor", "GraphView.Cluster.ForegroundColor",
      "GraphView.PaletteColor1", "GraphView.PaletteColor2", "GraphView.PaletteColor3", "GraphView.PaletteColor4",
      "GraphView.PaletteColor5", "GraphView.PaletteColor6", "GraphView.PaletteColor7", "GraphView.PaletteColor8",
  };
  for (auto &&name : { "light", "dark" }) {
    for (auto &&backend : { "text", "sixel" }) {
      auto path = find_theme_file(name, backend);
      if (path.empty()) {
        continue;
      }
      auto theme = std::make_shared<TextTheme>();
      CHECK(theme->load_file(path));
      for (auto const &key : keys) {
        CHECK(theme->get<std::optional<Color>>(key).has_value());
      }
    }
    auto text_path = find_theme_file(name);
    auto sixel_path = find_theme_file(name, "sixel");
    if (text_path.empty() or sixel_path.empty()) {
      continue;
    }
    auto text = std::make_shared<TextTheme>();
    auto sixel = std::make_shared<TextTheme>();
    CHECK(text->load_file(text_path));
    CHECK(sixel->load_file(sixel_path));
    for (auto const &key : keys) {
      CHECK((text->get<std::optional<Color>>(key) == sixel->get<std::optional<Color>>(key)));
    }
  }

  // The installed theme carries the built-in defaults, so a bare theme draws
  // diagrams without a file.
  auto installed = laf::LookAndFeel::get_current_theme();
  CHECK(installed != nullptr);
  for (auto const &key : keys) {
    CHECK(installed->get<std::optional<Color>>(key).has_value());
  }

  // One stylesheet for a markdown view: the diagram block nests under
  // MarkdownView and resolves through the view's scope.
  auto laf = laf::LookAndFeel::get_current();
  auto preview = laf->make_theme_text("MarkdownView {\n    DiagramView {\n        Box {\n            BorderColor: #123456\n        }\n    }\n}\n");
  CHECK(preview != nullptr);
  CHECK((preview->get<std::optional<Color>>("MarkdownView.DiagramView.Box.BorderColor") == Color { 0x12, 0x34, 0x56 }));
  CHECK(preview->get<std::optional<Color>>("DiagramView.Line.Color").has_value());
}
