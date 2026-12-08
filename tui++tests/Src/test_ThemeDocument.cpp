// ThemeDocument: the editable theme-file tree keeps the original lines and
// rewrites only the node that changed.

#include <tui++/theme/ThemeDocument.h>

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace tui;

namespace {

std::string find_theme_file(std::string const &name, std::string const &backend = "text") {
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

void test_parse_tree() {
  auto document = ThemeDocument { };
  document.load_text(R"(
// header
DropDownButton: Button {
    BackgroundColor: #c0c0c0 // the face
    Margin {
        Top: 1
    }
}
MyColor: Color #123456
MyFont: Font {
    Family: "Monospaced"
}
)");

  auto root = document.get_root();
  assert(root);
  assert(root->get_child_count() == 3);

  auto derived = document.find("DropDownButton");
  assert(derived and derived->is_block());
  assert(derived->get_base() == "Button");
  assert(not derived->is_declaration());
  assert(derived->get_child_count() == 2);

  auto color = document.find("DropDownButton.BackgroundColor");
  assert(color and color->is_property());
  assert(color->get_value() == "#c0c0c0");
  assert(color->get_comment() == "// the face");

  auto margin = document.find("DropDownButton.Margin");
  assert(margin and margin->is_block());
  assert(document.find("DropDownButton.Margin.Top")->get_value() == "1");

  auto declared_color = document.find("MyColor");
  assert(declared_color and declared_color->is_property());
  assert(declared_color->get_value() == "Color #123456");

  auto declared_font = document.find("MyFont");
  assert(declared_font and declared_font->is_block());
  assert(declared_font->is_declaration());
  assert(declared_font->get_base() == "Font");
}

void test_round_trip_files() {
  for (auto &&backend : { "text", "sixel" }) {
    for (auto &&name : { "default", "dark" }) {
      auto path = find_theme_file(name, backend);
      if (path.empty()) {
        continue;
      }
      auto document = ThemeDocument { };
      assert(document.load_file(path));
      auto text = document.text();

      auto original = std::ifstream { path, std::ios::binary };
      auto expected = std::string { std::istreambuf_iterator<char> { original }, std::istreambuf_iterator<char> { } };
      assert(text == expected);
    }
  }
}

void test_edit_rewrites_only_the_line() {
  auto document = ThemeDocument { };
  document.load_text("Button {\n    BackgroundColor: #c0c0c0\n    ForegroundColor: #000000\n}\n");
  auto before = document.text();

  auto face = document.find("Button.BackgroundColor");
  assert(face);
  document.set_value(face, "#102030");
  auto after = document.text();
  assert(after == "Button {\n    BackgroundColor: #102030\n    ForegroundColor: #000000\n}\n");
  assert(after.size() == before.size());

  // Comments survive a value edit.
  document.load_text("Button {\n    BackgroundColor: #c0c0c0 // face\n}\n");
  document.set_value(document.find("Button.BackgroundColor"), "#ffffff");
  assert(document.text() == "Button {\n    BackgroundColor: #ffffff // face\n}\n");
}

void test_base_editing() {
  auto document = ThemeDocument { };
  document.load_text("DropDownButton: Button {\n    ForegroundColor: #000000\n}\n");

  auto block = document.find("DropDownButton");
  assert(block and block->get_base() == "Button");

  document.set_base(block, "ToggleButton");
  assert(document.text() == "DropDownButton: ToggleButton {\n    ForegroundColor: #000000\n}\n");

  document.set_base(block, { });
  assert(document.text() == "DropDownButton {\n    ForegroundColor: #000000\n}\n");
}

void test_add_remove_property() {
  auto document = ThemeDocument { };
  document.load_text("Button {\n    ForegroundColor: #000000\n}\n");
  auto block = document.find("Button");
  assert(block);

  auto added = document.add_property(block, "BackgroundColor", "#123456");
  assert(added);
  assert(document.find("Button.BackgroundColor") == added);
  assert(document.text() == "Button {\n    ForegroundColor: #000000\n    BackgroundColor: #123456\n}\n");

  assert(document.remove_property(added));
  assert(document.text() == "Button {\n    ForegroundColor: #000000\n}\n");

  auto foreground = document.find("Button.ForegroundColor");
  assert(document.remove_property(foreground));
  assert(document.text() == "Button {\n}\n");
}

void test_base_resolution() {
  auto document = ThemeDocument { };
  document.load_text(R"(
Button {
    BackgroundColor: #000000
}
DropDownButton: Button {
    ForegroundColor: #111111
}
ComboBox {
    Button {
        BackgroundColor: #222222
    }
    DropDownButton: Button {
        ForegroundColor: #333333
    }
}
)");

  // The root block resolves to the root definition; the nested block resolves
  // to its sibling first, exactly as Theme::resolve_base does.
  assert(document.resolve_base("DropDownButton") == "Button");
  assert(document.resolve_base("ComboBox.DropDownButton") == "ComboBox.Button");
}

}

void test_ThemeDocument() {
  std::fprintf(stderr, "test_ThemeDocument: parse tree, round-trip and line edits\n");
  test_parse_tree();
  test_round_trip_files();
  test_edit_rewrites_only_the_line();
  test_base_editing();
  test_add_remove_property();
  test_base_resolution();
}
