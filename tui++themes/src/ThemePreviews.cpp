#include "ThemePreviews.h"

#include "ThemeTreeModel.h"

#include <tui++/Border.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/HorizontalAlignment.h>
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
#include <tui++/border/TitledBorder.h>
#include <tui++/Switch.h>
#include <tui++/Table.h>
#include <tui++/TextArea.h>
#include <tui++/TextBuffer.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/Theme.h>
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
#include <utility>
#include <vector>

namespace tui::editor {

namespace {

using namespace tui;

std::string last_segment(std::string const &path) {
  auto dot = path.rfind('.');
  return dot == std::string::npos ? path : path.substr(dot + 1);
}

int line_height() {
  auto metrics = screen.get_text_metrics();
  return metrics ? std::max(1, metrics->get_line_height()) : 1;
}

// The split sample names its panes, so its borders are explicit rather than
// the UI's untitled default. Recreate them whenever the preview theme changes:
// the pane keeps an explicit border verbatim.
void install_split_pane_borders(SplitPane &pane) {
  auto pane_border = [&pane](std::string title) {
    auto line = std::dynamic_pointer_cast<LineBorder>(laf::LookAndFeel::get_border(&pane, "SplitPane.Pane.Border"));
    if (not line) {
      auto color = laf::LookAndFeel::get<std::optional<Color>>(&pane, "SplitPane.ForegroundColor");
      if (not color) {
        color = pane.get_foreground_color();
      }
      line = std::make_shared<LineBorder>(Stroke::LIGHT, color);
    }
    auto alignment = parse_horizontal_alignment(laf::LookAndFeel::get<std::string>(&pane, "SplitPane.Pane.TitleAlignment", "LEFT"));
    return std::make_shared<TitledBorder>(
        std::move(line),
        laf::LookAndFeel::get<std::optional<Color>>(&pane, "SplitPane.Pane.FocusedColor"),
        std::move(title),
        laf::LookAndFeel::get<std::optional<Color>>(&pane, "SplitPane.Pane.TitleForegroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(&pane, "SplitPane.Pane.FocusedTitleForegroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(&pane, "SplitPane.Pane.TitleBackgroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(&pane, "SplitPane.Pane.FocusedTitleBackgroundColor"),
        alignment);
  };
  pane.get_left_pane()->set_border(pane_border("Left"));
  pane.get_right_pane()->set_border(pane_border("Right"));
  pane.get_left_pane()->invalidate();
  pane.get_right_pane()->invalidate();
  pane.get_left_pane()->revalidate();
  pane.get_right_pane()->revalidate();
  pane.repaint();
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
    refresh_preferred_size();
  }

  // The sample paints its target's themed border itself: a generic component
  // has no UI delegate to install one.
  void refresh_border() {
    set_border(laf::LookAndFeel::get_border(this->target + ".Border"));
  }

  // A label on one line inside the border and margin.
  void refresh_preferred_size() {
    auto metrics = screen.get_text_metrics();
    auto insets = get_insets();
    auto width = metrics ? metrics->get_width(this->label) : int(this->label.size());
    set_preferred_size(Dimension { width + 2 + insets.left + insets.right, line_height() + insets.top + insets.bottom });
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
  GlobalSample() {
    refresh_preferred_size();
  }

  // The text line and the shadow demo under it.
  void refresh_preferred_size() {
    auto metrics = screen.get_text_metrics();
    auto width = metrics ? metrics->get_width("Aa Bb 123") : 10;
    set_preferred_size(Dimension { std::max(10, width) + 4, 3 * line_height() });
  }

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
    // A document view reports one cell until it has a size; fix the sample's
    // preferred size so its rows do not re-measure around every paint.
    if (auto metrics = screen.get_text_metrics()) {
      area->set_preferred_size(Dimension { 24 * metrics->get_char_width(U'M'), 3 * metrics->get_line_height() });
    }
    return area;
  }
  if (name == "MarkdownView") {
    auto view = make_component<MarkdownView>();
    view->set_markdown("## Heading\n\nBody text with `code` and [a role]{.owner}.\n\n> [!NOTE]\n> A callout.\n\n::: owner\nAn owner turn.\n:::\n");
    // A document view has no intrinsic width (it wraps to what it is given)
    // and no measured height before its first paint; start it at a size that
    // shows the document instead of the one cell a zero preference allows.
    if (auto metrics = screen.get_text_metrics()) {
      view->set_preferred_size(Dimension { 40 * metrics->get_char_width(U'M'), 10 * metrics->get_line_height() });
    }
    return view;
  }
  if (name == "MenuBar") {
    auto bar = make_component<MenuBar>();
    auto add_menu = [&bar](std::string text, std::initializer_list<char const *> items) {
      auto menu = make_component<Menu>(std::move(text));
      for (auto item : items) {
        menu->add(item);
      }
      bar->add(menu);
    };
    add_menu("File", { "New", "Open", "Save" });
    add_menu("Edit", { "Cut", "Copy", "Paste" });
    add_menu("View", { "Zoom In", "Zoom Out" });
    add_menu("Help", { "About" });
    return bar;
  }
  if (name == "PopupMenu") {
    auto menu = make_component<PopupMenu>();
    menu->add("One");
    menu->add_separator();
    menu->add("Two");
    return menu;
  }
  if (name == "PopupMenuSeparator") {
    // The separator is a row of a popup menu; the sample is the menu it is
    // painted in, so the margin and the rule show in their real surroundings.
    auto menu = make_component<PopupMenu>();
    menu->add_separator();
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
    install_split_pane_borders(*pane);
    return pane;
  }
  return std::make_shared<GenericSample>(target);
}

std::shared_ptr<Component> PreviewRegistry::get(std::string const &target) {
  if (auto found = this->samples.find(target); found != this->samples.end()) {
    return found->second;
  }
  laf::LookAndFeel::ThemeScope scope(this->theme);
  auto sample = create(target);
  this->samples.emplace(target, sample);
  return sample;
}

int PreviewRegistry::height(std::string const &target) {
  laf::LookAndFeel::ThemeScope scope(this->theme);
  auto sample = get(target);
  return sample ? std::max(1, sample->get_preferred_size().height) : 1;
}

bool PreviewRegistry::fills(std::string const &target) {
  auto name = last_segment(target);
  return name == "Frame" or name == "Dialog" or name == "Panel" or name == "ScrollPane" or
      name == "SplitPane" or name == "Viewport";
}

Rectangle PreviewRegistry::place(std::string const &target, Rectangle const &cell, HorizontalAlignment horizontal, VerticalAlignment vertical) {
  laf::LookAndFeel::ThemeScope scope(this->theme);
  auto sample = get(target);
  auto preferred = sample ? sample->get_preferred_size() : Dimension { 1, 1 };
  // A document view re-wraps to the width it is given and reports no intrinsic
  // width before its first paint: it takes the cell's width instead of
  // collapsing to one column, and follows the column when the window resizes.
  auto stretches_width = dynamic_cast<MarkdownView *>(sample.get()) != nullptr;
  auto width = fills(target) or stretches_width ? cell.width : std::min(cell.width, std::max(1, preferred.width));
  auto height = fills(target) ? cell.height : std::min(cell.height, std::max(1, preferred.height));
  width = std::max(1, width);
  height = std::max(1, height);
  auto x = cell.x;
  if (horizontal == HorizontalAlignment::CENTER) {
    x += std::max(0, (cell.width - width) / 2);
  } else if (horizontal == HorizontalAlignment::RIGHT or horizontal == HorizontalAlignment::TRAILING) {
    x += std::max(0, cell.width - width);
  }
  auto y = cell.y;
  if (vertical == VerticalAlignment::CENTER) {
    y += std::max(0, (cell.height - height) / 2);
  } else if (vertical == VerticalAlignment::BOTTOM) {
    y += std::max(0, cell.height - height);
  }
  return { x, y, width, height };
}

void PreviewRegistry::refresh(std::shared_ptr<Theme> theme) {
  // Keep the theme the samples are leaving alive until their resources have
  // been replaced: a Themable still points at the theme that made it.
  auto previous = std::exchange(this->theme, std::move(theme));
  (void) previous;
  laf::LookAndFeel::ThemeScope scope(this->theme);
  for (auto &&[target, sample] : this->samples) {
    (void) target;
    if (not sample) {
      continue;
    }
    laf::update_ui_tree(*sample);
    if (auto split = dynamic_cast<SplitPane *>(sample.get())) {
      install_split_pane_borders(*split);
    } else if (auto generic = dynamic_cast<GenericSample *>(sample.get())) {
      generic->refresh_border();
      generic->refresh_preferred_size();
    } else if (auto global = dynamic_cast<GlobalSample *>(sample.get())) {
      global->refresh_preferred_size();
    }
    sample->invalidate();
  }
}

int ThemePreviewRenderer::get_preferred_height(TableCellMeasure const &measure) const {
  auto target = measure.value.get_if<std::string>();
  if (not target or target->empty() or not this->registry) {
    return 1;
  }
  auto line = measure.table.get_row_height();
  if (PreviewRegistry::fills(*target)) {
    return line;
  }
  // The anchor row grows only by the height the other merged rows do not
  // supply, so the block is at least the sample's preferred height.
  auto rows = std::max<size_t>(1, measure.table.get_cell_span(measure.row, measure.column).rows);
  return std::max(line, this->registry->height(*target) - int(rows - 1) * line);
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
  auto area = this->registry->place(*target, context.cell_bounds, context.horizontal, context.vertical);
  auto theme = this->registry->get_theme();
  laf::LookAndFeel::ThemeScope scope(theme);
  // The assigned preview size is not the sample's preferred size: a document
  // view would otherwise report the one-row cell it was painted in and make
  // the table re-measure the row around every paint.
  auto preferred = sample->get_preferred_size();
  sample->set_size(area.width, area.height);
  sample->validate();
  auto font = g.get_font();
  if (theme) {
    g.set_font(theme->get<Font>("Font", Font { }));
  }
  g.translate(0, area.y);
  sample->paint(g);
  g.translate(0, -area.y);
  g.set_font(font);
  sample->set_preferred_size(preferred);
}

}
