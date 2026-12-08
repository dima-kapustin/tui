#include "ThemeEditors.h"

#include "ThemeTreeModel.h"
#include "ThemeUtil.h"

#include <tui++/CheckBox.h>
#include <tui++/ColorChooser.h>
#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Table.h>
#include <tui++/TreeTable.h>
#include <tui++/table/CheckBoxCellEditor.h>
#include <tui++/table/ComboBoxCellEditor.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/event/FocusEvent.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace editor {

using namespace tui;

namespace {

std::shared_ptr<Frame> find_frame(tui::Component const *component) {
  for (auto current = component ? component->get_parent() : nullptr; current; current = current->get_parent()) {
    if (auto frame = std::dynamic_pointer_cast<Frame>(current)) {
      return frame;
    }
  }
  return { };
}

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

// A color cell opens the chooser on the edit gesture (double click or F2). The
// cell has no editor component of its own: the pick writes the new text back
// through the table and the next paint shows the swatch.
void pick_color(tui::Table &table, size_t row, size_t column, std::string const &raw) {
  auto frame = find_frame(&table);
  if (not frame) {
    return;
  }
  auto prefix = raw.starts_with("Color ") ? std::string("Color ") : std::string { };
  auto text = std::string_view(raw).substr(prefix.size());
  auto picked = tui::ColorChooser::show_dialog(frame, "Color", parse_hex_color(text));
  if (not picked) {
    table.request_focus(tui::FocusEvent::Cause::ACTIVATION);
    return;
  }
  table.value_changed(row, column, tui::CellValue(prefix + color_hex(*picked)));
  table.request_focus(tui::FocusEvent::Cause::ACTIVATION);
}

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
    auto items = std::vector<ComboBoxCellEditor::Item> { { ": (none)", tui::CellValue(": (none)") } };
    for (auto const &candidate : candidates) {
      auto text = ": " + candidate;
      items.push_back({ text, tui::CellValue(text) });
    }
    inner = std::make_shared<ComboBoxCellEditor>(std::move(items));
  } else if (node->is_property()) {
    auto raw = node->raw_value();
    if (is_hex_color(raw) or (raw.starts_with("Color ") and is_hex_color(std::string_view(raw).substr(6)))) {
      pick_color(table, row, column, raw);
      return;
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

void ThemeValueCellRenderer::paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const {
  dim_inherited(g, context);
  auto text = context.value.get_if<std::string>();
  if (not text) {
    TableCellRenderer::paint_cell(g, context);
    return;
  }
  auto color_text = std::string_view(*text);
  if (color_text.starts_with("Color ")) {
    color_text.remove_prefix(6);
  }
  if (not is_hex_color(color_text)) {
    TableCellRenderer::paint_cell(g, context);
    return;
  }

  auto color = parse_hex_color(color_text);
  auto swatch = std::max(1, context.table.get_cell_width());
  auto height = std::max(1, context.cell_bounds.height - 2);
  auto background = g.get_background_color();

  g.set_background_color(color);
  g.fill_rect(context.text_x, 1, swatch, height);
  g.set_background_color(background);
  g.draw_string(*text, context.text_x + swatch + 1, 0);
}

void ThemeNameCellRenderer::paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const {
  dim_inherited(g, context);
  TableCellRenderer::paint_cell(g, context);
}

}
