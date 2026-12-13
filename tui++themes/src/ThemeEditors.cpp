#include "ThemeEditors.h"

#include "ThemeTreeModel.h"
#include "ThemeUtil.h"

#include <tui++/CheckBox.h>
#include <tui++/ColorChooser.h>
#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Table.h>
#include <tui++/TreeTable.h>
#include <tui++/table/CheckBoxCellEditor.h>
#include <tui++/table/ComboBoxCellEditor.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/event/FocusEvent.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {

using namespace tui;

namespace {

bool inherited_at(tui::Table const &table, size_t row) {
  if (auto tree = dynamic_cast<TreeTable const *>(&table)) {
    auto node = std::dynamic_pointer_cast<ThemeItemNode>(tree->get_node_at_row(row));
    return node and node->inherited;
  }
  return false;
}

void dim_inherited(tui::Graphics &g, tui::TableCellContext const &context) {
  if (not inherited_at(context.table, context.row)) {
    return;
  }
  auto color = context.selected
      ? laf::LookAndFeel::get<Color>(&context.table, "Table.SelectionForegroundColor", Color { 255, 255, 255 })
      : laf::LookAndFeel::get<Color>(&context.table, "Tree.HashColor", Color { 128, 128, 128 });
  g.set_foreground_color(color);
}

// Opens the color chooser for a color cell as a popup under it. The cell has
// no editor component of its own: the pick writes the new text back through
// the table and the next paint shows the swatch. `prefix` stays in front of
// the written literal, so a one-line `Name: Color #RRGGBB` declaration keeps
// its type.
void pick_color(tui::Table &table, size_t row, size_t column, std::string_view prefix, tui::Color initial) {
  auto cell = table.get_cell_bounds(row, column);
  if (cell.empty()) {
    return;
  }
  auto origin = table.get_location_on_screen();
  auto location = tui::Point { origin.x + cell.x, origin.y + cell.y + cell.height };
  auto picked = tui::ColorChooser::show_popup(table.shared_from_this(), location, initial);
  if (not picked) {
    table.request_focus(tui::FocusEvent::Cause::ACTIVATION);
    return;
  }
  table.value_changed(row, column, tui::CellValue(std::string(prefix) + color_hex(*picked)));
  table.request_focus(tui::FocusEvent::Cause::ACTIVATION);
}

// A combo whose first item leaves the declaration list: choosing it opens the
// cell's ordinary editor for a value written out on the row itself instead of
// committing that item.
class LiteralChoiceCellEditor: public tui::ComboBoxCellEditor {
public:
  LiteralChoiceCellEditor(std::vector<Item> items, std::function<void(tui::Table &)> open_literal) :
      ComboBoxCellEditor(std::move(items)),
      open_literal(std::move(open_literal)) {
  }

protected:
  bool pick_handled(size_t index) override {
    if (index != 0) {
      return false;
    }
    // stop_editing drops the table's reference to this editor, so the call
    // below has to keep it alive.
    auto self = shared_from_this();
    if (auto table = get_table()) {
      table->stop_editing(false);
      this->open_literal(*table);
    }
    return true;
  }

private:
  std::function<void(tui::Table &)> open_literal;
};

// The first item is the cell's own literal value (or `(literal)` when the cell
// names a declaration); the rest are the declarations the value may name.
std::vector<ComboBoxCellEditor::Item> declaration_items(std::string const &raw, std::vector<std::string> const &declarations) {
  auto items = std::vector<ComboBoxCellEditor::Item> { };
  if (is_hex_color(raw)) {
    items.push_back({ raw, tui::CellValue(raw) });
  } else {
    items.push_back({ "(literal)", tui::CellValue() });
  }
  for (auto const &name : declarations) {
    items.push_back({ name, tui::CellValue(name) });
  }
  return items;
}

bool declares(std::vector<std::string> const &declarations, std::string const &value) {
  return std::find(declarations.begin(), declarations.end(), value) != declarations.end();
}

// A named value's items: the value written out (or `(literal)` when the cell
// names a declaration or none), `(none)`, then every declaration it may name.
std::vector<ComboBoxCellEditor::Item> named_reference_items(std::string const &raw, std::vector<std::string> const &declarations) {
  auto items = std::vector<ComboBoxCellEditor::Item> { };
  auto literal = raw.empty() or raw == "none" or declares(declarations, raw);
  if (literal) {
    items.push_back({ "(literal)", tui::CellValue() });
  } else {
    items.push_back({ raw, tui::CellValue(raw) });
  }
  items.push_back({ "(none)", tui::CellValue("none") });
  for (auto const &name : declarations) {
    items.push_back({ name, tui::CellValue(name) });
  }
  return items;
}

}

std::vector<RowActionButton> row_actions(ThemeItemNode const *item) {
  auto actions = std::vector<RowActionButton> { };
  if (not item or item->is_root()) {
    return actions;
  }
  if (item->is_removed()) {
    // A reverted row is shown struck out only so '+' can restore it.
    actions.push_back({ RowAction::ADD_PROPERTY, tui::Char { U'+' } });
    return actions;
  }
  if (item->is_renamable_global()) {
    actions.push_back({ RowAction::RENAME, tui::Char { U'R' } });
  }
  if (item->declaration) {
    actions.push_back({ RowAction::REMOVE_DECLARATION, tui::Char { U'-' } });
  } else if (item->is_property() and not item->inherited) {
    actions.push_back({ RowAction::REVERT_PROPERTY, tui::Char { U'-' } });
  } else if (item->is_block()) {
    auto parent = item->parent.lock();
    if (parent and parent->is_component_block()) {
      if (item->name == "Border") {
        actions.push_back({ RowAction::REMOVE_BORDER, tui::Char { U'-' } });
      } else if (item->name == "Shadow") {
        actions.push_back({ RowAction::REMOVE_SHADOW, tui::Char { U'-' } });
      } else if (item->name == "Margin" or item->name == "Insets") {
        actions.push_back({ RowAction::REMOVE_INSETS, tui::Char { U'-' } });
      }
    }
  }
  // The add action applies to almost every row, so it stays rightmost and
  // keeps its position while the other actions come and go.
  if (item->is_global() or item->is_block() or item->is_property()) {
    actions.push_back({ RowAction::ADD_PROPERTY, tui::Char { U'+' } });
  }
  return actions;
}

void ThemeValueCellEditor::start_editing(tui::Table &table, size_t row, size_t column) {
  auto tree = dynamic_cast<TreeTable *>(&table);
  if (not tree or column != 1) {
    return;
  }
  auto node = std::dynamic_pointer_cast<ThemeItemNode>(tree->get_node_at_row(row));
  if (not node) {
    return;
  }
  auto model = std::dynamic_pointer_cast<ThemeTreeModel>(tree->get_tree_table_model());

  std::shared_ptr<TableCellEditor> inner;

  if (node->is_base_editable() and model) {
    auto candidates = model->base_candidates(node);
    auto items = std::vector<ComboBoxCellEditor::Item> { };
    // A declaration's suffix is its value type, so it always keeps a base.
    if (not node->declaration) {
      if (node->is_border_block()) {
        // A border without a named base is the default line border (see
        // ThemeTreeModel::refresh_values).
        items.push_back({ ": LineBorder", tui::CellValue(": LineBorder") });
      } else {
        // An empty value is the cell's no-base state; the item spells it out.
        items.push_back({ ": (none)", tui::CellValue() });
      }
    }
    for (auto const &candidate : candidates) {
      if (not node->declaration and node->is_border_block() and candidate == "LineBorder") {
        continue; // the default item above is the line border
      }
      auto text = ": " + candidate;
      items.push_back({ text, tui::CellValue(text) });
    }
    inner = std::make_shared<ComboBoxCellEditor>(std::move(items));
  } else if (node->is_property()) {
    auto raw = node->raw_value();
    // A one-line color declaration keeps its `Color ` prefix; the chooser
    // edits the value behind it rather than replacing the declaration.
    if (raw.starts_with("Color ") and is_hex_color(std::string_view(raw).substr(6))) {
      pick_color(table, row, column, "Color ", parse_hex_color(std::string_view(raw).substr(6)));
      return;
    }

    auto colors = model ? model->declarations("Color") : std::vector<std::string> { };
    auto fonts = model ? model->declarations("Font") : std::vector<std::string> { };
    auto color_editor = [&](std::optional<tui::Color> seed) {
      auto initial = seed.value_or(tui::Color { 255, 255, 255 });
      return std::make_shared<LiteralChoiceCellEditor>(
          declaration_items(raw, colors),
          [row, column, initial](tui::Table &table) { pick_color(table, row, column, { }, initial); });
    };
    if (model and (node->name == "Border" or node->name == "Shadow")) {
      auto declarations = model->declarations(node->name);
      inner = std::make_shared<LiteralChoiceCellEditor>(
          named_reference_items(raw, declarations),
          [row, column](tui::Table &table) {
            auto text = std::make_shared<TableCellEditor>();
            text->start_editing(table, row, column);
          });
    } else if (is_hex_color(raw)) {
      if (colors.empty()) {
        pick_color(table, row, column, { }, parse_hex_color(raw));
        return;
      }
      inner = color_editor(parse_hex_color(raw));
    } else if (declares(colors, raw)) {
      inner = color_editor(model->declared_color(raw));
    } else if (declares(fonts, raw)) {
      inner = std::make_shared<LiteralChoiceCellEditor>(
          declaration_items(raw, fonts),
          [row, column](tui::Table &table) {
            auto text = std::make_shared<TableCellEditor>();
            text->start_editing(table, row, column);
          });
    } else if (is_bool_value(raw)) {
      inner = std::make_shared<CheckBoxCellEditor>();
    } else if (is_enum_key(node->name)) {
      auto items = std::vector<ComboBoxCellEditor::Item> { };
      for (auto const &choice : enum_choices(node->name, raw)) {
        items.push_back({ choice, tui::CellValue(choice) });
      }
      inner = std::make_shared<ComboBoxCellEditor>(std::move(items));
    } else {
      inner = std::make_shared<TableCellEditor>();
    }
  } else {
    return;
  }

  // The inner editor takes the table's active-editor slot as it starts, so
  // every commit, focus-loss and key-forwarder path runs against it.
  inner->start_editing(table, row, column);
}

namespace {

bool removed_row(tui::TableCellContext const &context) {
  auto table = dynamic_cast<tui::TreeTable const *>(&context.table);
  auto item = table ? std::dynamic_pointer_cast<ThemeItemNode>(table->get_node_at_row(context.row)) : nullptr;
  return item and item->is_removed();
}

}

void ThemeValueCellRenderer::paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const {
  dim_inherited(g, context);

  // Every value starts after one shared swatch slot: a color fills it, a
  // reference puts its colon there, a plain value leaves it blank, so all
  // values keep one indent.
  auto swatch = std::max(1, context.table.get_cell_width());
  auto text = context.value.get_if<std::string>();
  auto color_text = text ? std::string_view(*text) : std::string_view { };
  if (color_text.starts_with("Color ")) {
    color_text.remove_prefix(6);
  }
  if (text and is_hex_color(color_text)) {
    // A one-row text cell has no room for the inset the taller sixel rows get.
    auto height = std::max(1, context.cell_bounds.height);
    auto top = height > 2 ? 1 : 0;
    auto background = g.get_background_color();
    g.set_background_color(parse_hex_color(color_text));
    g.fill_rect(context.text_x, top, swatch, height - 2 * top);
    g.set_background_color(background);
  }

  auto shifted = context;
  if (removed_row(context)) {
    shifted.attributes |= tui::Attribute::CROSSED_OUT;
  }
  shifted.text_x += swatch + 1;
  shifted.text_width = std::max(1, context.text_width - swatch - 1);
  if (text and std::string_view(*text).starts_with(": ")) {
    // The colon takes the swatch slot, so the base name starts where plain
    // values and color text do.
    g.draw_string(":", context.text_x, 0);
    shifted.text = std::string_view(*text).substr(2);
  }
  TableCellRenderer::paint_cell(g, shifted);
}

void ThemeNameCellRenderer::paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const {
  dim_inherited(g, context);
  auto struck = context;
  if (removed_row(context)) {
    struck.attributes |= tui::Attribute::CROSSED_OUT;
  }
  TableCellRenderer::paint_cell(g, struck);
  if (not this->hover or this->hover->row != int(context.row) or this->hover->buttons.empty()) {
    return;
  }
  auto unit = std::max(1, context.table.get_cell_width());
  auto count = this->hover->buttons.size();
  auto start = row_action_start(context.cell_bounds.width, unit, count);
  if (start < 0) {
    return;
  }
  auto right = row_action_right(context.cell_bounds.width, unit);
  // Cover the name's tail under the glyphs; the cell's own background and
  // foreground already reflect the row's selection and inheritance.
  g.fill_rect(start, 0, right + unit - start, context.cell_bounds.height);
  for (auto index = size_t { 0 }; index != count; ++index) {
    g.draw_string(std::string(std::string_view(this->hover->buttons[index].glyph)), start + int(index) * 2 * unit, 0);
  }
}

}
