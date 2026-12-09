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

void test_declaration_types() {
  auto document = ThemeDocument { };
  document.load_text(R"(
Thin: LineBorder {
    Stroke: LIGHT
}
Alias: Thin {
    Stroke: DOUBLE
}
Pair: Alias {
}
MyFont: Font {
    Family: "Monospaced"
}
MyColor: Color #010203
ColorAlias: MyColor {
}
FontAlias: MyFont {
    Size: 12
}
Forward: Later {
}
Later: LineBorder {
}
Derived: Button {
}
CycleA: CycleB {
}
CycleB: CycleA {
}
)");
  auto type_of = [&document](std::string_view path) {
    auto node = document.find(path);
    return node ? node->declaration_type() : std::string { };
  };
  assert(type_of("Thin") == "Border");
  assert(type_of("Alias") == "Border");
  assert(type_of("Pair") == "Border");
  assert(type_of("MyFont") == "Font");
  assert(type_of("ColorAlias") == "Color");
  assert(type_of("FontAlias") == "Font");
  assert(type_of("Forward").empty());
  assert(type_of("Later") == "Border");
  assert(type_of("Derived").empty());
  assert(type_of("CycleA").empty());
  assert(type_of("CycleB").empty());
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

  // An inserted property stays editable: the text is rendered from the node.
  document.set_value(added, "#654321");
  assert(document.text() == "Button {\n    ForegroundColor: #000000\n    BackgroundColor: #654321\n}\n");

  assert(document.remove_property(added));
  assert(document.text() == "Button {\n    ForegroundColor: #000000\n}\n");

  auto foreground = document.find("Button.ForegroundColor");
  assert(document.remove_property(foreground));
  assert(document.text() == "Button {\n}\n");
}

void test_add_remove_block() {
  auto document = ThemeDocument { };
  document.load_text("Button {\n    ForegroundColor: #000000\n}\n");
  auto button = document.find("Button");
  auto border = document.add_block(button, "Border");
  assert(border);
  assert(document.add_property(border, "Stroke", "LIGHT"));
  auto color = document.add_property(border, "Color", "#ffffff");
  assert(color);
  assert(document.text() ==
      "Button {\n    ForegroundColor: #000000\n    Border {\n        Stroke: LIGHT\n        Color: #ffffff\n    }\n}\n");

  // A field of an added block stays editable too.
  document.set_value(color, "#123456");
  assert(document.text().find("Color: #123456") != std::string::npos);

  assert(document.remove_block(border));
  assert(document.text() == "Button {\n    ForegroundColor: #000000\n}\n");

  // A file block owns its closing brace and the lines between; removing it
  // leaves the block before and after it untouched.
  document.load_text("Button {\n    Border {\n        Stroke: LIGHT\n    }\n    ForegroundColor: #000000\n}\n");
  auto real = document.find("Button.Border");
  assert(document.remove_block(real));
  assert(document.text() == "Button {\n    ForegroundColor: #000000\n}\n");
}

void test_block_none() {
  auto document = ThemeDocument { };
  document.load_text("Button {\n    Border {\n        Stroke: LIGHT\n    }\n    ForegroundColor: #000000\n}\n");
  auto border = document.find("Button.Border");
  assert(document.set_block_none(border));
  assert(document.text() == "Button {\n    Border: none\n    ForegroundColor: #000000\n}\n");

  // Adding the block again replaces the `none` property.
  auto added = document.add_block(document.find("Button"), "Border");
  assert(added and added->is_block());
  assert(document.text().find("Border: none") == std::string::npos);
  assert(document.text().find("Border {") != std::string::npos);

  // The same for a block added in this session.
  auto document2 = ThemeDocument { };
  document2.load_text("Button {\n}\n");
  auto empty = document2.find("Button");
  auto block = document2.add_block(empty, "Margin");
  assert(block and document2.add_property(block, "Top", "1"));
  assert(document2.set_block_none(block));
  assert(document2.text() == "Button {\n    Margin: none\n}\n");
  assert(document2.add_block(empty, "Margin"));
  assert(document2.text().find("Margin {") != std::string::npos);
}

void test_insert_block() {
  auto document = ThemeDocument { };
  document.load_text("Font {\n}\nThin: LineBorder {\n}\nFrame {\n}\n");
  auto root = document.get_root();

  // Inserted ahead of the first component, at the top level: no indentation,
  // and the component follows the declaration.
  auto added = document.insert_block(root, 2, "MyThin", "LineBorder");
  assert(added and added->get_path() == "MyThin");
  assert(document.add_property(added, "Stroke", "DOUBLE"));
  assert(document.text() ==
      "Font {\n}\nThin: LineBorder {\n}\nMyThin: LineBorder {\n    Stroke: DOUBLE\n}\nFrame {\n}\n");

  // Two insertions at the same index keep the document's child order: the
  // later insertion renders first, because it is the earlier sibling.
  auto first = document.insert_block(root, 2, "Alpha", "LineBorder");
  auto second = document.insert_block(root, 2, "Beta", "LineBorder");
  assert(first and second);
  auto text = document.text();
  assert(text.find("Beta: LineBorder {\n}\nAlpha: LineBorder {\n}\nMyThin: LineBorder {\n    Stroke: DOUBLE\n}\nFrame {") != std::string::npos);

  // An insertion that names no sibling appends to the file.
  auto last = document.insert_block(root, root->get_child_count(), "Last", "LineBorder");
  assert(last);
  auto appended = document.text();
  assert(appended.ends_with("Frame {\n}\nLast: LineBorder {\n}\n"));
}

void test_rename_declaration() {
  auto document = ThemeDocument { };
  document.load_text(R"(
Thin: LineBorder {
    Stroke: DOUBLE
}
Alias: Thin {
}
Accent: Color #112233
Button {
    Border: Thin
    BackgroundColor: Accent
}
)");

  auto thin = document.find("Thin");
  assert(document.rename_declaration(thin, "Thick"));
  assert(document.find("Thick") == thin);
  assert(document.find("Thick.Stroke"));
  assert(not document.find("Thin"));
  auto text = document.text();
  assert(text.find("Thick: LineBorder") != std::string::npos);
  assert(text.find("Alias: Thick") != std::string::npos);
  assert(text.find("Border: Thick") != std::string::npos);

  auto accent = document.find("Accent");
  assert(document.rename_declaration(accent, "Primary"));
  assert(not document.find("Accent"));
  text = document.text();
  assert(text.find("Primary: Color #112233") != std::string::npos);
  assert(text.find("BackgroundColor: Primary") != std::string::npos);

  // A taken name is refused and changes nothing.
  assert(not document.rename_declaration(document.find("Thick"), "Primary"));
  assert(document.find("Thick"));

  // Naming the unnamed Font default keeps its type in the header.
  auto defaults = ThemeDocument { };
  defaults.load_text("Font {\n    Size: 16\n}\n");
  auto font = defaults.find("Font");
  assert(font);
  defaults.set_base(font, "Font");
  assert(defaults.rename_declaration(font, "Body"));
  assert(defaults.text() == "Body: Font {\n    Size: 16\n}\n");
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
  test_declaration_types();
  test_round_trip_files();
  test_edit_rewrites_only_the_line();
  test_base_editing();
  test_add_remove_property();
  test_add_remove_block();
  test_insert_block();
  test_rename_declaration();
  test_block_none();
  test_base_resolution();
}
