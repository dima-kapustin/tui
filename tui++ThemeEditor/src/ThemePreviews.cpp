#include "ThemePreviews.h"

#include "ThemeTreeModel.h"

#include <tui++/Border.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/MarkdownView.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/PopupMenu.h>
#include <tui++/RadioButton.h>
#include <tui++/ScrollBar.h>
#include <tui++/SplitPane.h>
#include <tui++/Switch.h>
#include <tui++/Table.h>
#include <tui++/TextArea.h>
#include <tui++/TextBuffer.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/ToggleButton.h>
#include <tui++/ToolTip.h>
#include <tui++/Tree.h>
#include <tui++/TreeTable.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/DefaultTreeModel.h>

#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace editor {

namespace {

using namespace tui;

std::string last_segment(std::string const &path) {
  auto dot = path.rfind('.');
  return dot == std::string::npos ? path : path.substr(dot + 1);
}

Color face_color(std::string const &path, Color fallback) {
  if (auto color = laf::LookAndFeel::get<std::optional<Color>>(path + ".BackgroundColor")) {
    return *color;
  }
  return fallback;
}

Color text_color(std::string const &path, Color fallback) {
  if (auto color = laf::LookAndFeel::get<std::optional<Color>>(path + ".ForegroundColor")) {
    return *color;
  }
  return fallback;
}

class GenericSample: public Component {
  std::string target;
  std::string label;

public:
  explicit GenericSample(std::string target) :
      target(std::move(target)),
      label(last_segment(this->target)) {
    refresh_border();
  }

  // The sample paints its target's themed border itself: a generic component
  // has no UI delegate to install one.
  void refresh_border() {
    set_border(laf::LookAndFeel::get_border(this->target + ".Border"));
  }

  void paint(Graphics &g) override {
    auto background = face_color(this->target, laf::LookAndFeel::get<Color>("Frame.BackgroundColor", Color { 32, 32, 32 }));
    auto foreground = text_color(this->target, laf::LookAndFeel::get<Color>("Frame.ForegroundColor", Color { 224, 224, 224 }));
    g.set_background_color(background);
    g.fill_rect(0, 0, get_width(), get_height());
    paint_border(g);
    g.set_foreground_color(foreground);
    auto insets = get_insets();
    auto metrics = screen.get_text_metrics();
    auto line = metrics ? std::max(1, metrics->get_line_height()) : 1;
    auto content = std::max(0, get_height() - insets.top - insets.bottom);
    g.draw_string(this->label, 1 + insets.left, insets.top + std::max(0, (content - line) / 2));
  }
};

class GlobalSample: public Component {
public:
  void paint(Graphics &g) override {
    auto background = laf::LookAndFeel::get<std::optional<Color>>("Screen.BackgroundColor");
    if (not background) {
      background = laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor");
    }
    auto foreground = laf::LookAndFeel::get<std::optional<Color>>("Frame.ForegroundColor");
    g.set_background_color(background.value_or(Color { 32, 32, 32 }));
    g.fill_rect(0, 0, get_width(), get_height());
    g.set_foreground_color(foreground.value_or(Color { 224, 224, 224 }));
    g.set_font(laf::LookAndFeel::get<Font>("Font"));
    g.draw_string("Aa Bb 123", 1, 0);

    auto metrics = screen.get_text_metrics();
    auto line = std::max(1, metrics->get_line_height());
    auto left = 1;
    auto top = line * 2;
    auto width = std::max(1, get_width() - 4);
    auto height = std::max(1, line);
    if (laf::LookAndFeel::get<bool>("Shadow.Enabled", true)) {
      g.set_background_color(Color { 96, 96, 96 });
      g.fill_rect(left + std::max(1, line / 2), top + std::max(1, line / 2), width, height);
    }
    g.set_background_color(face_color("PopupMenu", Color { 192, 192, 192 }));
    g.fill_rect(left, top, width, height);
    g.set_foreground_color(text_color("PopupMenu", Color { 0, 0, 0 }));
    g.draw_string("shadow", left + 2, top);
  }
};

}

std::shared_ptr<Component> PreviewRegistry::create(std::string const &target) {
  auto name = last_segment(target);
  if (target == "Global") {
    return std::make_shared<GlobalSample>();
  }
  if (name == "Button") {
    return make_component<Button>("Button");
  }
  if (name == "ToggleButton") {
    return make_component<ToggleButton>("Toggle");
  }
  if (name == "CheckBox") {
    return make_component<CheckBox>("Check");
  }
  if (name == "RadioButton") {
    return make_component<RadioButton>("Radio");
  }
  if (name == "Switch") {
    return make_component<Switch>("Switch");
  }
  if (name == "TextField") {
    return make_component<TextField>("Text", 14);
  }
  if (name == "ComboBox") {
    auto combo = make_component<ComboBox>(std::vector<std::string> { "One", "Two", "Three" });
    combo->set_selected_index(0);
    return combo;
  }
  if (name == "List") {
    auto model = std::make_shared<DefaultListModel>(std::vector<std::string> { "Alpha", "Beta", "Gamma" });
    auto list = make_component<List>(model);
    list->set_selected_index(0);
    return list;
  }
  if (name == "MenuItem") {
    return make_component<MenuItem>("Item");
  }
  if (name == "ToolTip") {
    auto tip = make_component<ToolTip>();
    tip->set_tip_text("Tip");
    return tip;
  }
  if (name == "ScrollBar") {
    return make_component<ScrollBar>(Orientation::VERTICAL);
  }
  if (name == "TextArea") {
    auto buffer = TextBuffer::create_empty();
    buffer->replace(0, 0, "line one\nline two\nline three");
    auto area = make_component<TextArea>();
    area->set_buffer(buffer);
    return area;
  }
  if (name == "MarkdownView") {
    auto view = make_component<MarkdownView>();
    view->set_markdown("## Heading\n\nBody text with `code`.\n");
    return view;
  }
  if (name == "MenuBar") {
    auto bar = make_component<MenuBar>();
    auto menu = make_component<Menu>("File");
    menu->add("Open");
    bar->add(menu);
    return bar;
  }
  if (name == "PopupMenu") {
    auto menu = make_component<PopupMenu>();
    menu->add("One");
    menu->add("Two");
    return menu;
  }
  if (name == "Tree") {
    auto root = make_tree_node("root");
    root->add(make_tree_node("node"));
    root->add(make_tree_node("leaf"));
    auto tree = make_component<Tree>();
    tree->set_model(std::make_shared<DefaultTreeModel>(root));
    tree->set_expanded(root, true);
    return tree;
  }
  if (name == "Table") {
    auto model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
        { "One", "1" },
        { "Two", "2" },
    });
    auto table = make_component<Table>();
    table->set_model(model);
    table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
        TableColumn { "Name", 10, { } },
        TableColumn { "Value", 6, { } },
    }));
    return table;
  }
  if (name == "SplitPane") {
    auto pane = make_component<SplitPane>();
    auto left = make_component<Panel>();
    auto right = make_component<Panel>();
    pane->set_left_component(left);
    pane->set_right_component(right);
    return pane;
  }
  return std::make_shared<GenericSample>(target);
}

std::shared_ptr<Component> PreviewRegistry::get(std::string const &target) {
  if (auto found = this->samples.find(target); found != this->samples.end()) {
    return found->second;
  }
  auto sample = create(target);
  this->samples.emplace(target, sample);
  return sample;
}

int PreviewRegistry::rows_for(std::string_view name) {
  if (name == "Global") {
    return 3;
  }
  if (name == "List") {
    return 3;
  }
  if (name == "ScrollBar") {
    return 5;
  }
  if (name == "PopupMenu") {
    return 2;
  }
  if (name == "TextArea" or name == "Tree" or name == "Table") {
    return 3;
  }
  if (name == "MarkdownView") {
    return 4;
  }
  if (name == "SplitPane") {
    return 3;
  }
  if (name == "Button" or name == "ToggleButton" or name == "CheckBox" or name == "RadioButton" or
      name == "Switch" or name == "TextField" or name == "ComboBox" or name == "MenuItem" or name == "ToolTip" or
      name == "MenuBar") {
    return 1;
  }
  return 2;
}

int PreviewRegistry::height(std::string const &target) {
  auto metrics = screen.get_text_metrics();
  auto line = metrics ? std::max(1, metrics->get_line_height()) : 1;
  auto height = rows_for(last_segment(target)) * line;
  if (auto sample = get(target)) {
    // A border adds its own insets in screen units, and a component whose
    // preferred height includes them (a popup menu, a tooltip) is already tall
    // enough; the larger of the two keeps the sample from clipping.
    if (auto border = sample->get_border()) {
      auto insets = border->get_border_insets(*sample);
      height = std::max(height + insets.top + insets.bottom, sample->get_preferred_size().height);
    }
  }
  return height;
}

void PreviewRegistry::refresh() {
  for (auto &&[target, sample] : this->samples) {
    (void) target;
    if (not sample) {
      continue;
    }
    if (auto generic = dynamic_cast<GenericSample *>(sample.get())) {
      generic->refresh_border();
    }
    laf::update_ui_tree(*sample);
    sample->invalidate();
  }
}

int ThemePreviewRenderer::get_preferred_height(TableCellMeasure const &measure) const {
  auto target = measure.value.get_if<std::string>();
  if (not target or target->empty() or not this->registry) {
    return 1;
  }
  return this->registry->height(*target);
}

void ThemePreviewRenderer::paint_cell(Graphics &g, TableCellContext const &context) const {
  auto target = context.value.get_if<std::string>();
  if (not target or target->empty() or not this->registry) {
    return;
  }
  auto sample = this->registry->get(*target);
  if (not sample) {
    return;
  }
  auto height = std::min(context.cell_bounds.height, this->registry->height(*target));
  sample->set_size(std::max(1, context.cell_bounds.width), std::max(1, height));
  sample->validate();
  auto offset = std::max(0, (context.cell_bounds.height - height) / 2);
  g.translate(0, offset);
  sample->paint(g);
  g.translate(0, -offset);
}

}
