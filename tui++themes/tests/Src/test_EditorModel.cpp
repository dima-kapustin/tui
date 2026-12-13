// The editor's model: the rows a theme document builds, the actions a hovered
// row offers, and the role a row keeps after an in-place rename.

#include "ThemeActions.h"
#include "ThemeTreeModel.h"

#include <tui++/CellValue.h>
#include <tui++/theme/ThemeDocument.h>

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace tui;
using editor::RowAction;

// A document and the model built over it, with path lookup into the view.
struct Session {
  std::shared_ptr<ThemeDocument> document = std::make_shared<ThemeDocument>();
  std::shared_ptr<editor::ThemeTreeModel> model;

  explicit Session(std::string_view text, bool show_inherited = false) {
    this->document->load_text(text);
    this->model = std::make_shared<editor::ThemeTreeModel>(this->document, show_inherited);
  }

  std::shared_ptr<editor::ThemeItemNode> item(std::string_view path) const {
    return find(this->model->get_root_item(), path);
  }

  // The Global view node has no document path; it is the root's first child.
  std::shared_ptr<editor::ThemeItemNode> global() const {
    for (auto const &child : this->model->get_root_item()->children) {
      if (child->is_global()) {
        return child;
      }
    }
    return { };
  }

  static std::shared_ptr<editor::ThemeItemNode> find(std::shared_ptr<editor::ThemeItemNode> const &node, std::string_view path) {
    if (node->path == path) {
      return node;
    }
    for (auto const &child : node->children) {
      if (auto found = find(child, path)) {
        return found;
      }
    }
    return { };
  }
};

bool has_action(std::vector<editor::RowActionButton> const &actions, RowAction action) {
  for (auto const &button : actions) {
    if (button.action == action) {
      return true;
    }
  }
  return false;
}

std::string const *cell_text(CellValue const &value) {
  return value.get_if<std::string>();
}

void test_row_actions() {
  auto session = Session { R"(
Font {
    Size: 16
}
Thin: LineBorder {
    Stroke: DOUBLE
}
Accent: Color #112233
Button {
    BackgroundColor: #c0c0c0
    Border {
        Stroke: LIGHT
    }
}
)" };

  // The view root is not a document row; the Global group can add a
  // declaration to the root and offers no rename or remove.
  assert(editor::row_actions(session.model->get_root_item().get()).empty());
  auto global = session.global();
  assert(global and global->is_global());
  assert(has_action(editor::row_actions(global.get()), RowAction::ADD_PROPERTY));

  // The unnamed Font default can be named but not removed.
  auto font = session.item("Font");
  assert(font and font->is_renamable_global());
  auto font_actions = editor::row_actions(font.get());
  assert(has_action(font_actions, RowAction::RENAME));
  assert(not has_action(font_actions, RowAction::REMOVE_DECLARATION));

  // A named declaration can be renamed and removed.
  auto thin = session.item("Thin");
  assert(thin);
  auto thin_actions = editor::row_actions(thin.get());
  assert(has_action(thin_actions, RowAction::RENAME));
  assert(has_action(thin_actions, RowAction::REMOVE_DECLARATION));

  // A one-line color declaration is a declaration too: it renames and removes
  // like a block, and the model reports its type.
  auto accent = session.item("Accent");
  assert(accent and accent->declaration);
  assert(accent->declaration_type() == "Color");
  auto accent_actions = editor::row_actions(accent.get());
  assert(has_action(accent_actions, RowAction::RENAME));
  assert(has_action(accent_actions, RowAction::REMOVE_DECLARATION));
  auto colors = session.model->declarations("Color");
  assert(std::find(colors.begin(), colors.end(), "Accent") != colors.end());

  // An own property reverts; an inline Border block under a component can be
  // removed as a block.
  auto own = session.item("Button.BackgroundColor");
  assert(own);
  assert(has_action(editor::row_actions(own.get()), RowAction::REVERT_PROPERTY));

  auto border = session.item("Button.Border");
  assert(border);
  auto border_actions = editor::row_actions(border.get());
  assert(has_action(border_actions, RowAction::REMOVE_BORDER));
  assert(not has_action(border_actions, RowAction::REMOVE_SHADOW));
}

void test_inherited_property_has_no_revert() {
  auto session = Session { R"(
Button {
    BackgroundColor: #c0c0c0
}
DropDownButton: Button {
}
)",
      true };

  auto inherited = session.item("DropDownButton.BackgroundColor");
  assert(inherited and inherited->inherited);
  auto actions = editor::row_actions(inherited.get());
  assert(has_action(actions, RowAction::ADD_PROPERTY));
  assert(not has_action(actions, RowAction::REVERT_PROPERTY));
  assert(not has_action(actions, RowAction::REMOVE_DECLARATION));
}

// Adding a property applies to nearly every row, so its glyph stays last and
// keeps its position while the other actions come and go.
void test_add_action_is_rightmost() {
  auto session = Session { R"(
Font {
    Size: 16
}
Thin: LineBorder {
    Stroke: DOUBLE
}
Button {
    BackgroundColor: #c0c0c0
}
DropDownButton: Button {
}
)",
      true };

  auto walk = [](std::shared_ptr<editor::ThemeItemNode> const &node, auto &self) -> void {
    if (not node->is_root()) {
      auto actions = editor::row_actions(node.get());
      assert(not actions.empty());
      assert(actions.back().action == RowAction::ADD_PROPERTY);
    }
    for (auto const &child : node->children) {
      self(child, self);
    }
  };
  walk(session.model->get_root_item(), walk);
}

// Naming an unnamed default turns it into a declaration of its own type, and
// the value column follows: Font { } shows `: Font` once named.
void test_rename_default_keeps_its_role() {
  auto session = Session { "Font {\n    Size: 16\n}\nShadow {\n    Enabled: true\n}\n" };

  auto font = session.item("Font");
  assert(font and font->is_renamable_global());
  assert(not font->declaration);

  session.model->value_changed(font, 0, CellValue("Body"));
  auto body = session.item("Body");
  assert(body);
  assert(session.document->text() == "Body: Font {\n    Size: 16\n}\nShadow {\n    Enabled: true\n}\n");
  assert(body->declaration);
  assert(body->is_renamable_global());
  auto body_value = cell_text(body->value_value);
  assert(body_value and *body_value == ": Font");
  assert(has_action(editor::row_actions(body.get()), RowAction::RENAME));

  // The same rename on Shadow used to keep the cached value-block role and
  // show no type in the value column.
  auto shadow = session.item("Shadow");
  assert(shadow and shadow->is_renamable_global());
  session.model->value_changed(shadow, 0, CellValue("MyShadow"));
  auto named = session.item("MyShadow");
  assert(named and named->declaration);
  assert(not named->value_block);
  auto shadow_value = cell_text(named->value_value);
  assert(shadow_value and *shadow_value == ": Shadow");
  assert(session.document->text().find("MyShadow: Shadow {") != std::string::npos);
}

// A block's value cell shows its named base; a border without one shows the
// default class the theme builds for it, while other blocks show an empty
// cell.
void test_block_value_shows_named_base_only() {
  auto session = Session { R"(
Thin: LineBorder {
    Stroke: DOUBLE
}
Button {
    Border {
        Stroke: LIGHT
    }
    Shadow {
        Color: #000000
    }
}
Popup {
    Border: Thin {
    }
}
)" };

  auto button = session.item("Button");
  assert(button and button->is_component_block());
  assert(not cell_text(button->value_value));

  auto inline_border = session.item("Button.Border");
  assert(inline_border and inline_border->is_border_block());
  auto inline_border_value = cell_text(inline_border->value_value);
  assert(inline_border_value and *inline_border_value == ": LineBorder");

  auto inline_shadow = session.item("Button.Shadow");
  assert(inline_shadow and inline_shadow->is_shadow_block());
  assert(not cell_text(inline_shadow->value_value));

  auto based = session.item("Popup.Border");
  assert(based and based->is_border_block());
  auto based_value = cell_text(based->value_value);
  assert(based_value and *based_value == ": Thin");

  // A declaration's suffix is its class, not a named base.
  auto thin = session.item("Thin");
  auto thin_value = cell_text(thin->value_value);
  assert(thin_value and *thin_value == ": LineBorder");

  // The default item commits the implicit line border without writing the
  // suffix into the document.
  auto before = session.document->text();
  session.model->value_changed(inline_border, 1, CellValue(": LineBorder"));
  assert(inline_border->base().empty());
  assert(session.document->text() == before);
  auto default_value = cell_text(inline_border->value_value);
  assert(default_value and *default_value == ": LineBorder");

  // An empty pick clears a named base; the cell falls back to LineBorder.
  session.model->value_changed(based, 1, CellValue());
  assert(based->base().empty());
  auto cleared = cell_text(based->value_value);
  assert(cleared and *cleared == ": LineBorder");
  assert(session.document->text().find("Border: Thin") == std::string::npos);

  session.model->value_changed(based, 1, CellValue(": Thin"));
  assert(based->base() == "Thin");
  auto restored = cell_text(based->value_value);
  assert(restored and *restored == ": Thin");
}

// Renaming a declaration moves the view paths and rewrites the references in
// the document; a name the parser cannot read leaves the row unchanged.
void test_rename_declaration_updates_view() {
  auto session = Session { R"(
Thin: LineBorder {
}
Accent: Color #112233
Button {
    Border: Thin
    BackgroundColor: Accent
}
)" };

  auto thin = session.item("Thin");
  assert(thin and thin->is_renamable_global());
  session.model->value_changed(thin, 0, CellValue("Thick"));
  assert(session.item("Thick") == thin);
  assert(not session.item("Thin"));
  auto text = session.document->text();
  assert(text.find("Thick: LineBorder") != std::string::npos);
  assert(text.find("Border: Thick") != std::string::npos);

  auto accent = session.item("Accent");
  assert(accent);
  session.model->value_changed(accent, 0, CellValue("Primary"));
  assert(session.item("Primary") == accent);
  assert(accent->declaration_type() == "Color");
  text = session.document->text();
  assert(text.find("Primary: Color #112233") != std::string::npos);
  assert(text.find("BackgroundColor: Primary") != std::string::npos);

  // A name with a space is not an identifier; the row keeps its old name.
  session.model->value_changed(accent, 0, CellValue("two words"));
  assert(accent->name == "Primary");
  assert(session.document->text().find("Primary: Color #112233") != std::string::npos);
}

// The tree lists the Global group first and sorts the component blocks by
// name; the declarations inside Global sort the same way. The document keeps
// the file order Save writes.
void test_root_children_sorted() {
  auto session = Session { R"(
Zebra {
}
Font {
    Size: 16
}
Thin: LineBorder {
}
Accent: Color #112233
Apple {
}
)" };

  auto root = session.model->get_root_item();
  assert(root->children.size() == 3); // Global, Apple, Zebra
  assert(root->children[0]->is_global());
  assert(root->children[1]->name == "Apple");
  assert(root->children[2]->name == "Zebra");

  auto global = session.global();
  assert(global->children.size() == 3);
  assert(global->children[0]->name == "Accent");
  assert(global->children[1]->name == "Font");
  assert(global->children[2]->name == "Thin");

  // Sorting is the view's, not the document's: Save keeps the written order.
  auto text = session.document->text();
  assert(text.find("Zebra {") < text.find("Font {"));
  assert(text.find("Font {") < text.find("Thin: LineBorder"));
}

}

void test_EditorModel() {
  std::fprintf(stderr, "test_EditorModel: rows, actions and in-place renames\n");
  test_row_actions();
  test_inherited_property_has_no_revert();
  test_add_action_is_rightmost();
  test_rename_default_keeps_its_role();
  test_block_value_shows_named_base_only();
  test_rename_declaration_updates_view();
  test_root_children_sorted();
}
