#include <tui++/FileChooser.h>

#include <tui++/BorderLayout.h>
#include <tui++/CellValue.h>
#include <tui++/ComboBox.h>
#include <tui++/DropDownButton.h>
#include <tui++/IconButton.h>
#include <tui++/InputMap.h>
#include <tui++/KeyStroke.h>
#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/Graphics.h>
#include <tui++/list/ListCellRenderer.h>
#include <tui++/Messages.h>
#include <tui++/Panel.h>
#include <tui++/Popup.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/SplitPane.h>
#include <tui++/Symbols.h>
#include <tui++/Table.h>
#include <tui++/TextMetrics.h>
#include <tui++/Tree.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>
#include <tui++/border/LineBorder.h>
#include <tui++/border/TitledBorder.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TableUI.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/DefaultTreeModel.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <compare>
#include <cstdint>
#include <ctime>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace tui {

namespace {

constexpr int PLACES_WIDTH = 24;

std::string symbol_text(Char const &symbol) {
  return std::string(std::string_view(symbol));
}

std::string normalize_extension(std::string extension) {
  if (extension.empty()) {
    return extension;
  }
  if (extension.front() != '.') {
    extension.insert(extension.begin(), '.');
  }
  std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
    return char(std::tolower(c));
  });
  return extension;
}

std::vector<std::string> normalize_extensions(std::vector<std::string> const &extensions) {
  auto result = std::vector<std::string> { };
  result.reserve(extensions.size());
  for (auto const &extension : extensions) {
    result.push_back(normalize_extension(extension));
  }
  return result;
}

std::strong_ordering compare_names(std::string_view left, std::string_view right) {
  auto fold = [](char c) {
    return char(std::tolower(static_cast<unsigned char>(c)));
  };
  auto common = std::min(left.size(), right.size());
  for (auto i = std::size_t { 0 }; i < common; ++i) {
    auto left_char = fold(left[i]);
    auto right_char = fold(right[i]);
    if (left_char != right_char) {
      return left_char <=> right_char;
    }
  }
  return left.size() <=> right.size();
}

// The longest glyph suffix of `text` that fits `max_width`, after U+2026.
// A cut on a path separator is preferred, so the head reads as a whole
// directory rather than through the middle of a name.
std::string elide_head(TextMetrics const &metrics, std::string_view text, int max_width) {
  if (metrics.get_width(text) <= max_width) {
    return std::string(text);
  }
  constexpr auto ELLIPSIS = std::string_view { "\xE2\x80\xA6" };
  auto room = max_width - metrics.get_width(ELLIPSIS);
  if (room <= 0) {
    return { };
  }
  auto separator = [](char c) {
    return c == '/' or c == '\\';
  };
  for (auto offset = std::size_t { 0 }; offset < text.size();) {
    auto cluster = util::cluster_at(text, offset);
    if (cluster.length == 0) {
      break;
    }
    if (separator(text[offset]) and metrics.get_width(text.substr(offset)) <= room) {
      return std::string(ELLIPSIS) + std::string(text.substr(offset));
    }
    offset += cluster.length;
  }
  for (auto offset = std::size_t { 0 }; offset < text.size();) {
    auto cluster = util::cluster_at(text, offset);
    if (cluster.length == 0) {
      break;
    }
    if (metrics.get_width(text.substr(offset)) <= room) {
      return std::string(ELLIPSIS) + std::string(text.substr(offset));
    }
    offset += cluster.length;
  }
  return { };
}

// The middles of a path are less telling than its root and its last
// directory: keep `C:\` (or `/`) and the longest tail that starts a path
// component, and use the free width to keep leading components too. A
// relative path has no head, so its shortened form starts with the ellipsis.
std::string elide_middle(TextMetrics const &metrics, std::string_view text, int max_width) {
  if (metrics.get_width(text) <= max_width) {
    return std::string(text);
  }
  constexpr auto ELLIPSIS = std::string_view { "\xE2\x80\xA6" };
  auto ellipsis = metrics.get_width(ELLIPSIS);
  if (max_width <= ellipsis) {
    return { };
  }
  auto separator = [](char c) {
    return c == '/' or c == '\\';
  };

  auto head_end = std::size_t { 0 };
  if (text.size() >= 3 and text[1] == ':' and separator(text[2])) {
    head_end = 3;
  } else if (not text.empty() and separator(text[0])) {
    head_end = 1;
  }
  auto head = text.substr(0, head_end);
  auto room = max_width - ellipsis - metrics.get_width(head);
  if (room <= 0) {
    return elide_head(metrics, text, max_width);
  }

  for (auto offset = head_end; offset < text.size();) {
    auto cluster = util::cluster_at(text, offset);
    if (cluster.length == 0) {
      break;
    }
    if (separator(text[offset]) and metrics.get_width(text.substr(offset)) <= room) {
      auto tail = text.substr(offset);
      // Use leftover cells for leading components, up to the tail.
      for (auto lead = head_end; lead < offset;) {
        auto lead_cluster = util::cluster_at(text, lead);
        if (lead_cluster.length == 0) {
          break;
        }
        if (separator(text[lead])) {
          auto candidate = text.substr(0, lead + 1);
          if (metrics.get_width(candidate) + ellipsis + metrics.get_width(tail) > max_width) {
            break;
          }
          head = candidate;
        }
        lead += lead_cluster.length;
      }
      return std::string(head) + std::string(ELLIPSIS) + std::string(tail);
    }
    offset += cluster.length;
  }
  return elide_head(metrics, text, max_width);
}

std::string place_text(std::filesystem::path const &path, bool favourite) {
  return symbol_text(favourite ? Symbols::HEART : Symbols::BULLET) + ' ' + path.string();
}

// A place row keeps its marker, shows the whole path when the row has room,
// and elides the middle of the path when it does not. The width comes from
// the paint, so dragging the split divider re-elides the row.
class PlaceRenderer final: public ListCellRenderer {
public:
  int get_preferred_width(ListCellMeasure const &measure) const override {
    // Only the marker is intrinsic: the path follows the row's width.
    auto space = measure.text.find(' ');
    if (space == std::string_view::npos) {
      return 0;
    }
    if (auto metrics = screen.get_text_metrics()) {
      return metrics->get_width(measure.text.substr(0, space + 1));
    }
    return int(space) + 1;
  }

  void paint_cell(Graphics &g, ListCellContext const &context) const override {
    auto space = context.text.find(' ');
    auto metrics = screen.get_text_metrics();
    if (space == std::string_view::npos or not metrics) {
      g.draw_string(context.text, context.text_x, 0);
      return;
    }
    auto marker = context.text.substr(0, space + 1);
    auto path = context.text.substr(space + 1);
    auto width = context.text_width - metrics->get_width(marker);
    auto text = metrics->get_width(path) <= width ? std::string(context.text) : std::string(marker) + elide_middle(*metrics, path, width);
    g.draw_string(text, context.text_x, 0);
  }
};

std::string pattern_text(std::vector<std::string> const &extensions) {
  auto text = std::string { };
  for (auto const &extension : extensions) {
    if (not text.empty()) {
      text += ", ";
    }
    text += '*';
    text += normalize_extension(extension);
  }
  return text;
}

std::string filter_text(FileChooser::Filter const &filter) {
  if (not filter.label.empty()) {
    return std::string(Messages::get(filter.label));
  }
  if (filter.extensions.empty()) {
    return std::string(Messages::get("All files"));
  }
  return pattern_text(filter.extensions);
}

std::string human_size(std::int64_t bytes) {
  if (bytes < 1024) {
    return std::format("{} B", bytes);
  }
  auto value = double(bytes);
  auto unit = 0;
  while (value >= 1024.0 and unit < 4) {
    value /= 1024.0;
    ++unit;
  }
  constexpr char const *units[] = { "B", "KB", "MB", "GB", "TB" };
  return std::format("{:.1f} {}", value, units[unit]);
}

std::string date_text(std::int64_t seconds) {
  if (seconds <= 0) {
    return { };
  }
  auto time = std::time_t(seconds);
  auto broken_down = std::tm { };
#if defined(_WIN32)
  if (localtime_s(&broken_down, &time) != 0) {
    return { };
  }
#else
  if (not localtime_r(&time, &broken_down)) {
    return { };
  }
#endif
  return std::format("{:04}-{:02}-{:02} {:02}:{:02}", broken_down.tm_year + 1900, broken_down.tm_mon + 1, broken_down.tm_mday,
                     broken_down.tm_hour, broken_down.tm_min);
}

// Sizes read as figures: the column's own renderer keeps them flush right.
class RightAlignedRenderer final: public TableCellRenderer {
public:
  void paint_cell(Graphics &g, TableCellContext const &context) const override {
    auto aligned = context;
    aligned.horizontal = HorizontalAlignment::RIGHT;
    TableCellRenderer::paint_cell(g, aligned);
  }
};

// The chooser's table is read-only: a name is never edited in place.
class FileTableModel final: public DefaultTableModel {
public:
  bool is_cell_editable(size_t, size_t) const override {
    return false;
  }
};

// Enter and a double-click open the selected entry, as they do on the list.
class FileTable final: public Table {
public:
  FileTable() = default;

  void set_activation(std::function<void()> handler) {
    this->activation = std::move(handler);
  }

  bool activate() const {
    if (not this->activation) {
      return false;
    }
    this->activation();
    return true;
  }

protected:
  std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  std::function<void()> activation;
};

class FileTableUI final: public laf::TableUI {
protected:
  void key_pressed(KeyEvent &e) override {
    auto &table = static_cast<FileTable &>(*this->table);
    if (not table.is_editing() and e.get_key_code() == KeyEvent::VK_ENTER and not table.is_header_focused() and table.activate()) {
      e.consume();
      return;
    }
    TableUI::key_pressed(e);
  }

  void mouse_clicked(MouseClickEvent &e) override {
    auto &table = static_cast<FileTable &>(*this->table);
    if (e.button == MouseEvent::LEFT_BUTTON and e.click_count >= 2 and table.get_cell_at(e.x, e.y) and table.activate()) {
      e.consume();
      return;
    }
    TableUI::mouse_clicked(e);
  }
};

std::shared_ptr<laf::ComponentUI> FileTable::create_ui() {
  return std::make_shared<FileTableUI>();
}

// One row of the path popup: the component's name is the value the tree draws,
// and the full path is what a pick navigates to.
class PathNode final: public DefaultMutableTreeNode {
public:
  PathNode(CellValue value, std::filesystem::path path) :
      DefaultMutableTreeNode(std::move(value)), path(std::move(path)) {
  }

  std::filesystem::path path;
};

}

// A screen-wide press listener: a press outside the path tree's popup and its
// arrow dismisses it. The same shape ComboBox uses for its dropdown.
class FileChooser::PathDismissObserver final: public EventListener<Event> {
public:
  explicit PathDismissObserver(std::function<void(MousePressEvent &)> handler) :
      handler(std::move(handler)) {
  }

  void event_dispatched(Event &e) override {
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      this->handler(static_cast<MousePressEvent &>(e));
    }
  }

private:
  std::function<void(MousePressEvent &)> handler;
};

FileChooser::FileChooser(std::shared_ptr<Window> const &owner, std::string const &title, Options options) :
    base(owner, title, ModalityType::MODELESS), options(std::move(options)), mode(this->options.mode) {
}

FileChooser::~FileChooser() {
  hide_path_tree();
}

void FileChooser::init() {
  base::init();
  set_buttons(ButtonSet::OK_CANCEL);

  this->filters = this->options.filters;
  if (std::ranges::none_of(this->filters, [](Filter const &filter) {
        return filter.extensions.empty();
      })) {
    this->filters.push_back(Filter { });
  }
  for (auto &filter : this->filters) {
    filter.extensions = normalize_extensions(filter.extensions);
  }

  this->path_field = make_component<PathField>(24);
  this->path_field->set_extensions(this->filters.front().extensions);
  this->path_field->set_kind(this->options.directories_only ? PathField::Kind::DIRECTORIES : PathField::Kind::FILES);
  this->path_field->set_submit_handler([this](std::filesystem::path const &path) {
    auto error = std::error_code { };
    if (std::filesystem::is_directory(path, error)) {
      set_directory(path);
    } else {
      this->path_field->set_path(path);
    }
  });

  auto filter_items = std::vector<std::string> { };
  filter_items.reserve(this->filters.size());
  for (auto const &filter : this->filters) {
    filter_items.push_back(filter_text(filter));
  }
  this->filter_combo = make_component<ComboBox>(std::move(filter_items));
  this->filter_combo->set_selected_index(0);
  this->filter_combo->set_visible(this->filters.size() > 1 and not this->options.directories_only);
  this->filter_combo->add_listener([this](ActionEvent &) {
    if (auto index = this->filter_combo->get_selected_index()) {
      set_filter(*index);
    }
  });

  this->up_button = make_component<IconButton>(symbol_text(Symbols::ARROW_UP), 1, 1);
  this->up_button->set_tool_tip_text(std::string(Messages::get("Up")));
  this->up_button->set_action([this] {
    open_parent();
  });

  this->path_button = make_component<DropDownButton>();
  this->path_button->set_tool_tip_text(std::string(Messages::get("Path")));
  this->path_button->add_listener(MousePressEvent::MOUSE_PRESSED, [this](MousePressEvent &e) {
    if (e.button != MouseEvent::LEFT_BUTTON) {
      return;
    }
    if (is_path_tree_visible()) {
      hide_path_tree();
    } else {
      show_path_tree();
    }
    e.consume();
  });

  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width('M');
  auto line = metrics->get_line_height();
  // The combo's arrow measures to nothing without the combo's margin; give it
  // the same two-cell strip the combo lays it out in.
  this->path_button->set_preferred_size(Dimension { 2 * cell, line });

  // A cell of leading room keeps the glyph off the dialog's edge.
  auto up_row = make_component<Panel>();
  up_row->set_layout(std::make_shared<BorderLayout>());
  auto up_gap = make_component<Panel>();
  up_gap->set_preferred_size(Dimension { cell, line });
  up_row->add(up_gap, BorderLayout::WEST);
  up_row->add(this->up_button, BorderLayout::CENTER);

  auto path_combo = make_component<Panel>();
  path_combo->set_layout(std::make_shared<BorderLayout>());
  path_combo->add(this->path_field, BorderLayout::CENTER);
  path_combo->add(this->path_button, BorderLayout::EAST);

  auto path_row = make_component<Panel>();
  path_row->set_layout(std::make_shared<BorderLayout>());
  path_row->add(up_row, BorderLayout::WEST);
  path_row->add(path_combo, BorderLayout::CENTER);
  path_row->add(this->filter_combo, BorderLayout::EAST);

  this->path_field->add_listener([this](ChangeEvent &) {
    hide_path_tree();
  });
  add_listener([this](KeyEvent &e) {
    if (e.id != KeyEvent::KEY_PRESSED or not is_path_tree_visible()) {
      return;
    }
    auto selected = this->path_tree->get_selection_model()->get_selected_node();
    auto row = this->path_tree->get_row_for_node(selected);
    switch (e.get_key_code()) {
    case KeyEvent::VK_ESCAPE:
      hide_path_tree();
      e.consume();
      return;
    case KeyEvent::VK_UP:
      if (row > 0) {
        this->path_tree->select_row(std::size_t(row - 1));
      }
      e.consume();
      return;
    case KeyEvent::VK_DOWN:
      if (row >= 0 and row + 1 < int(this->path_tree->get_row_count())) {
        this->path_tree->select_row(std::size_t(row + 1));
      }
      e.consume();
      return;
    case KeyEvent::VK_ENTER:
      activate_path_tree();
      e.consume();
      return;
    default:
      return;
    }
  });

  this->list_model = std::make_shared<DefaultListModel>();
  this->list = make_component<List>(this->list_model);
  this->list->add_listener([this](ActionEvent &) {
    activate_list();
  });

  this->table_model = std::make_shared<FileTableModel>();
  auto file_table = make_component<FileTable>();
  file_table->set_model(this->table_model);
  file_table->set_activation([this] {
    open_selected();
  });
  auto columns = std::vector<TableColumn> {
      { .title = "Name", .width = 18, .model_column = 0, .weight = 1 },
  };
  if (not this->options.directories_only) {
    columns.push_back({ .title = "Size", .width = 10, .renderer = std::make_shared<RightAlignedRenderer>(), .model_column = 1 });
  }
  columns.push_back({ .title = "Modified", .width = 18, .model_column = 2 });
  file_table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::move(columns)));
  this->table = file_table;
  this->table_model->set_column_format(0, cell_format_of<Entry>(
      [](Entry const &entry, std::string &out) {
        out = entry.name;
        if (entry.directory) {
          out += '/';
        }
      },
      [](std::string_view) -> std::optional<Entry> {
        return std::nullopt;
      },
      [](Entry const &left, Entry const &right) {
        return compare_names(left.name, right.name);
      }));
  auto size_format = CellFormat { };
  size_format.text = [](CellValue const &value, std::string &out) {
    if (auto size = value.get_if<std::int64_t>()) {
      out = human_size(*size);
    }
  };
  this->table_model->set_column_format(1, std::move(size_format));
  auto modified_format = CellFormat { };
  modified_format.text = [](CellValue const &value, std::string &out) {
    if (auto seconds = value.get_if<std::int64_t>()) {
      out = date_text(*seconds);
    }
  };
  this->table_model->set_column_format(2, std::move(modified_format));
  file_table->set_row_selection_enabled(true);

  // One viewport, whose view is the list or the table: a layout slot holds a
  // single component, so two centered scroll panes would hide the list.
  this->entries_scroll = make_component<ScrollPane>();
  set_mode(this->mode);

  auto view_host = make_component<Panel>();
  view_host->set_layout(std::make_shared<BorderLayout>());
  view_host->add(this->entries_scroll, BorderLayout::CENTER);

  this->places_model = std::make_shared<DefaultListModel>();
  this->places_list = make_component<List>(this->places_model);
  this->places_list->set_cell_renderer(std::make_shared<PlaceRenderer>());
  this->places_list->add_listener([this](MouseMoveEvent &e) {
    // A row is not a component, so the list's tooltip follows the pointer.
    // The list is registered from set_places, which keeps the hover delay
    // running while the text changes under the pointer.
    auto tool_tip = std::string(Messages::get("Places"));
    if (auto index = this->places_list->get_index_at(e.y); index and *index < this->places.size()) {
      tool_tip = this->places[*index].string();
    }
    if (this->places_list->get_tool_tip_text() != tool_tip) {
      this->places_list->set_tool_tip_text(tool_tip);
    }
  });
  this->places_list->add_listener([this](ActionEvent &) {
    activate_places();
  });
  this->places_scroll = make_component<ScrollPane>();
  this->places_scroll->set_viewport_view(this->places_list);

  auto face = laf::LookAndFeel::get<Color>(this, "Dialog.BackgroundColor", Color { 0xC0, 0xC0, 0xC0 });
  // A pane is a content surface with a header strip of its own, not the
  // dialog's face; the lists and the table paint the same surface.
  auto surface = laf::LookAndFeel::get<Color>(this, "List.BackgroundColor", Color { 0xFF, 0xFF, 0xFF });

  auto places_panel = make_component<Panel>();
  places_panel->set_layout(std::make_shared<BorderLayout>());
  places_panel->set_preferred_size(Dimension { PLACES_WIDTH * cell, 12 * line });
  places_panel->set_background_color(surface);
  places_panel->add(this->places_scroll, BorderLayout::CENTER);

  view_host->set_background_color(surface);

  auto split = make_component<SplitPane>();
  split->set_name("file chooser split");
  split->set_orientation(Orientation::HORIZONTAL);
  split->set_background_color(face);
  // The places column keeps its width; extra space goes to the files.
  split->set_resize_weight(0.0);
  split->set_divider_location(PLACES_WIDTH * cell);
  // The frames already separate the panes; the one-touch arrows sit on their
  // facing borders instead of a divider line.
  split->set_divider_rendered(false);
  split->set_one_touch_expandable(true);
  auto pane_border = [&split](std::string title, HorizontalAlignment alignment) {
    auto line = std::dynamic_pointer_cast<LineBorder>(laf::LookAndFeel::get_border(split.get(), "SplitPane.Pane.Border"));
    if (not line) {
      auto color = laf::LookAndFeel::get<std::optional<Color>>(split.get(), "SplitPane.ForegroundColor");
      if (not color) {
        color = split->get_foreground_color();
      }
      line = std::make_shared<LineBorder>(Stroke::LIGHT, color);
    }
    return std::make_shared<TitledBorder>(
        std::move(line),
        laf::LookAndFeel::get<std::optional<Color>>(split.get(), "SplitPane.Pane.FocusedColor"),
        std::move(title),
        laf::LookAndFeel::get<std::optional<Color>>(split.get(), "SplitPane.Pane.TitleForegroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(split.get(), "SplitPane.Pane.FocusedTitleForegroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(split.get(), "SplitPane.Pane.TitleBackgroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(split.get(), "SplitPane.Pane.FocusedTitleBackgroundColor"),
        alignment);
  };
  split->get_left_pane()->set_border(pane_border(std::string(Messages::get("Places")), HorizontalAlignment::CENTER));
  split->get_right_pane()->set_border(pane_border(std::string(Messages::get("Files")), HorizontalAlignment::CENTER));
  split->get_left_pane()->invalidate();
  split->get_right_pane()->invalidate();
  split->set_left_component(places_panel);
  split->set_right_component(view_host);

  auto content = make_component<Panel>();
  content->set_layout(std::make_shared<BorderLayout>());
  content->set_preferred_size(Dimension { 76 * cell, 16 * line });
  content->add(path_row, BorderLayout::NORTH);
  content->add(split, BorderLayout::CENTER);
  add(content);

  for (auto const &scroll : { this->entries_scroll, this->places_scroll }) {
    if (auto viewport = scroll->get_viewport()) {
      viewport->set_background_color(surface);
    }
  }

  auto input_map = std::make_shared<InputMap>();
  input_map->emplace(KeyStroke { KeyEvent::VK_UP, InputEvent::ALT_DOWN }, "parent");
  input_map->emplace(KeyStroke { KeyEvent::VK_BACK_SPACE, InputEvent::NO_MODIFIERS }, "parent");
  laf::LookAndFeel::replace_input_map(this, WHEN_IN_FOCUSED_WINDOW, input_map);
  get_action_map()->emplace("parent", [this](ActionEvent &) {
    open_parent();
  });

  set_places(this->options.recent, this->options.favourites);
  set_directory(std::filesystem::current_path());
}

bool FileChooser::accepts(Entry const &entry) const {
  if (entry.directory) {
    return true;
  }
  if (this->options.directories_only) {
    return false;
  }
  auto const &extensions = this->filters[this->filter_index].extensions;
  if (not extensions.empty()) {
    auto extension = entry.path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
      return char(std::tolower(c));
    });
    if (std::ranges::find(extensions, extension) == extensions.end()) {
      return false;
    }
  }
  return not this->options.predicate or this->options.predicate(entry.path);
}

void FileChooser::set_directory(std::filesystem::path const &directory) {
  hide_path_tree();
  auto previous = this->directory;
  this->directory = directory.empty() ? std::filesystem::current_path() : directory;
  this->path_field->set_path(this->directory);
  refresh(previous != this->directory ? previous : std::filesystem::path { });
  if (this->up_button) {
    auto parent = this->directory.parent_path();
    this->up_button->set_enabled(not parent.empty() and parent != this->directory);
  }
}

void FileChooser::open_parent() {
  auto parent = this->directory.parent_path();
  if (parent.empty() or parent == this->directory) {
    return;
  }
  set_directory(parent);
}

void FileChooser::set_filter(std::size_t index) {
  if (index >= this->filters.size()) {
    return;
  }
  if (this->filter_combo) {
    this->filter_combo->set_selected_index(index);
  }
  this->filter_index = index;
  this->path_field->set_extensions(this->filters[index].extensions);
  refresh();
}

void FileChooser::refresh(std::filesystem::path const &preferred) {
  auto keep = preferred;
  if (keep.empty()) {
    if (auto entry = selected_entry()) {
      keep = entry->path;
    }
  }
  this->entries.clear();
  auto error = std::error_code { };
  auto iterator = std::filesystem::directory_iterator(this->directory, error);
  if (not error) {
    for (; iterator != std::filesystem::directory_iterator(); iterator.increment(error)) {
      if (error) {
        break;
      }
      auto entry = Entry { iterator->path(), iterator->path().filename().string() };
      auto entry_error = std::error_code { };
      entry.directory = iterator->is_directory(entry_error);
      if (not entry_error and not entry.directory and iterator->is_regular_file(entry_error)) {
        entry.size = iterator->file_size(entry_error);
      }
      auto time_error = std::error_code { };
      auto modified = iterator->last_write_time(time_error);
      if (not time_error) {
        auto system = std::chrono::time_point_cast<std::chrono::system_clock::duration>(std::chrono::file_clock::to_sys(modified));
        entry.modified = std::int64_t(std::chrono::system_clock::to_time_t(system));
      }
      if (entry_error or not accepts(entry)) {
        continue;
      }
      this->entries.push_back(std::move(entry));
    }
  }
  std::ranges::sort(this->entries, [](Entry const &left, Entry const &right) {
    if (left.directory != right.directory) {
      return left.directory > right.directory;
    }
    return compare_names(left.name, right.name) < 0;
  });
  rebuild_models(keep);
}

void FileChooser::rebuild_models(std::filesystem::path const &preferred) {
  auto items = std::vector<std::string> { };
  items.reserve(this->entries.size());
  auto rows = std::vector<std::vector<CellValue>> { };
  rows.reserve(this->entries.size());
  for (auto const &entry : this->entries) {
    items.push_back(entry.directory ? entry.name + "/" : entry.name);
    rows.push_back({ CellValue(entry), entry.directory ? CellValue { } : CellValue(std::int64_t(entry.size)),
                     CellValue(entry.modified) });
  }
  this->list_model->set_items(std::move(items));
  this->table_model->set_rows(std::move(rows));

  if (this->entries.empty()) {
    this->list->get_selection_model()->clear_selection();
    this->table->get_selection_model()->clear_selection();
    return;
  }
  select_path(preferred);
}

void FileChooser::select_path(std::filesystem::path const &path) {
  auto index = std::size_t { 0 };
  if (not path.empty()) {
    if (auto found = std::ranges::find(this->entries, path, &Entry::path); found != this->entries.end()) {
      index = std::size_t(std::distance(this->entries.begin(), found));
    }
  }
  this->list->set_selected_index(index);

  auto const &selected = this->entries[index].path;
  auto row = std::size_t { 0 };
  for (auto candidate = std::size_t { 0 }; candidate < this->table->get_row_count(); ++candidate) {
    auto const &value = this->table->get_value_at(candidate, 0);
    if (auto entry = value.get_if<Entry>(); entry and entry->path == selected) {
      row = candidate;
      break;
    }
  }
  this->table->select_cell(row, 0);
}

std::vector<std::filesystem::path> FileChooser::get_entries() const {
  auto result = std::vector<std::filesystem::path> { };
  result.reserve(this->entries.size());
  if (this->mode == Mode::LIST or not this->table) {
    for (auto const &entry : this->entries) {
      result.push_back(entry.path);
    }
    return result;
  }
  for (auto row = std::size_t { 0 }; row < this->table->get_row_count(); ++row) {
    auto const &value = this->table->get_value_at(row, 0);
    if (auto entry = value.get_if<Entry>()) {
      result.push_back(entry->path);
    }
  }
  return result;
}

std::optional<FileChooser::Entry> FileChooser::selected_entry() const {
  if (this->mode == Mode::LIST or not this->table) {
    auto index = this->list->get_selected_index();
    if (index and *index < this->entries.size()) {
      return this->entries[*index];
    }
    return std::nullopt;
  }
  auto cell = this->table->get_selection_model()->get_selected_cell();
  if (not cell) {
    return std::nullopt;
  }
  auto const &value = this->table->get_value_at(cell->row, 0);
  if (auto entry = value.get_if<Entry>()) {
    return *entry;
  }
  return std::nullopt;
}

std::optional<std::filesystem::path> FileChooser::get_selected_path() const {
  if (get_result() == StandardButton::CANCEL or get_result() == StandardButton::NO) {
    return std::nullopt;
  }
  if (auto entry = selected_entry()) {
    if (entry->directory) {
      return this->options.directories_only ? std::optional<std::filesystem::path> { entry->path } : std::nullopt;
    }
    return entry->path;
  }
  auto typed = this->path_field->get_path();
  if (typed.empty()) {
    return std::nullopt;
  }
  auto error = std::error_code { };
  if (std::filesystem::is_regular_file(typed, error)) {
    return typed;
  }
  if (this->options.directories_only and std::filesystem::is_directory(typed, error)) {
    return typed;
  }
  return std::nullopt;
}

void FileChooser::open_selected() {
  if (auto entry = selected_entry()) {
    if (entry->directory) {
      if (this->options.directories_only) {
        this->path_field->set_path(entry->path);
      } else {
        set_directory(entry->path);
      }
    } else {
      this->path_field->set_path(entry->path);
    }
    return;
  }
  auto typed = this->path_field->get_path();
  auto error = std::error_code { };
  if (std::filesystem::is_directory(typed, error)) {
    set_directory(typed);
  }
}

void FileChooser::activate_list() {
  open_selected();
}

void FileChooser::set_mode(Mode mode) {
  this->mode = mode;
  if (not this->entries_scroll) {
    return;
  }
  if (mode == Mode::TABLE) {
    this->entries_scroll->set_viewport_view(this->table);
  } else {
    this->entries_scroll->set_viewport_view(this->list);
  }
}

void FileChooser::sort_by(int column, bool ascending) {
  if (this->mode == Mode::TABLE) {
    this->table->set_sort_key(Table::SortKey { std::size_t(std::max(0, column)), ascending });
    return;
  }
  auto preferred = std::filesystem::path { };
  if (auto entry = selected_entry()) {
    preferred = entry->path;
  }
  std::ranges::sort(this->entries, [ascending](Entry const &left, Entry const &right) {
    if (left.directory != right.directory) {
      return left.directory > right.directory;
    }
    return ascending ? compare_names(left.name, right.name) < 0 : compare_names(left.name, right.name) > 0;
  });
  rebuild_models(preferred);
}

void FileChooser::set_places(std::vector<std::filesystem::path> recent, std::vector<std::filesystem::path> favourites) {
  this->places.clear();
  this->place_favourite.clear();
  auto add = [this](std::filesystem::path const &path, bool favourite) {
    if (path.empty() or std::ranges::find(this->places, path) != this->places.end()) {
      return;
    }
    this->places.push_back(path);
    this->place_favourite.push_back(favourite);
  };
  for (auto const &path : favourites) {
    add(path, true);
  }
  for (auto const &path : recent) {
    add(path, false);
  }
  auto items = std::vector<std::string> { };
  items.reserve(this->places.size());
  for (auto i = std::size_t { 0 }; i != this->places.size(); ++i) {
    items.push_back(place_text(this->places[i], this->place_favourite[i]));
  }
  this->places_model->set_items(std::move(items));
  // A non-empty text registers the list with the tooltip manager before the
  // pointer's first enter, so the hover delay starts with the list.
  if (this->places_list) {
    this->places_list->set_tool_tip_text(std::string(Messages::get("Places")));
  }
}

void FileChooser::open_place(std::size_t index) {
  if (index < this->places.size()) {
    set_directory(this->places[index]);
  }
}

void FileChooser::activate_places() {
  if (auto index = this->places_list->get_selected_index()) {
    open_place(*index);
  }
}

bool FileChooser::is_path_tree_visible() const {
  return this->path_popup and this->path_popup->get_window() and this->path_popup->get_window()->is_visible();
}

void FileChooser::show_path_tree() {
  if (is_path_tree_visible()) {
    return;
  }

  if (not this->path_tree) {
    this->path_tree = make_component<Tree>();
    this->path_tree->add_listener([this](MouseClickEvent &e) {
      if (e.button == MouseEvent::LEFT_BUTTON) {
        activate_path_tree();
      }
    });
    this->path_tree_scroll = make_component<ScrollPane>();
    this->path_tree_scroll->set_viewport_view(this->path_tree);
    if (auto viewport = this->path_tree_scroll->get_viewport()) {
      viewport->set_background_color(laf::LookAndFeel::get<Color>(this, "Tree.BackgroundColor", Color { 0xC0, 0xC0, 0xC0 }));
    }
    auto at = this->path_field->get_location_on_screen();
    this->path_popup = std::make_unique<Popup>(this->path_field, this->path_tree_scroll, at.x, at.y + this->path_field->get_height());
  }

  auto chain = std::vector<std::filesystem::path> { };
  auto current = this->directory;
  for (;;) {
    chain.push_back(current);
    auto parent = current.parent_path();
    if (parent.empty() or parent == current) {
      break;
    }
    current = parent;
  }
  std::ranges::reverse(chain);

  auto label = [](std::filesystem::path const &path) {
    auto name = path.filename().string();
    return name.empty() ? path.string() : name;
  };
  auto root = std::make_shared<PathNode>(CellValue(chain.front().string()), chain.front());
  auto node = root;
  auto selected = root;
  for (auto i = std::size_t { 1 }; i < chain.size(); ++i) {
    auto child = std::make_shared<PathNode>(CellValue(label(chain[i])), chain[i]);
    node->add(child);
    node = child;
    selected = child;
  }

  this->path_tree->set_model(std::make_shared<DefaultTreeModel>(root));
  auto expand = std::shared_ptr<DefaultMutableTreeNode> { root };
  while (expand) {
    this->path_tree->set_expanded(expand, true);
    if (expand->get_child_count() == 0) {
      break;
    }
    expand = std::dynamic_pointer_cast<DefaultMutableTreeNode>(expand->get_child(0));
  }
  auto row = this->path_tree->get_row_for_node(selected);
  if (row >= 0) {
    this->path_tree->select_row(std::size_t(row));
  }

  auto metrics = screen.get_text_metrics();
  auto line = metrics->get_line_height();
  // The popup reads as part of the path control: its width is the field's,
  // not the tree's longest row, so opening it does not resize the dialog.
  auto width = this->path_field->get_width();
  auto height = std::max(1, std::min(int(chain.size()), 10)) * line;
  this->path_tree_scroll->set_preferred_size(Dimension { width, height });

  if (this->path_dismiss) {
    screen.remove_listener(this->path_dismiss);
    this->path_dismiss.reset();
  }
  this->path_dismiss = std::make_shared<PathDismissObserver>([this](MousePressEvent &e) {
    auto source = std::dynamic_pointer_cast<Component>(e.source);
    if (not source) {
      return;
    }
    for (auto c = source; c; c = c->get_parent()) {
      if (c.get() == this->path_button.get()) {
        return;
      }
    }
    if (this->path_popup and source->get_containing_window() == this->path_popup->get_window()) {
      return;
    }
    hide_path_tree();
  });
  screen.add_listener(EventType::MOUSE_PRESS, this->path_dismiss);

  this->path_popup->show();
}

void FileChooser::hide_path_tree() {
  if (this->path_popup) {
    this->path_popup->hide();
  }
  if (this->path_dismiss) {
    screen.remove_listener(this->path_dismiss);
    this->path_dismiss.reset();
  }
}

void FileChooser::activate_path_tree() {
  if (not this->path_tree) {
    return;
  }
  auto node = std::dynamic_pointer_cast<PathNode>(this->path_tree->get_selection_model()->get_selected_node());
  if (not node) {
    return;
  }
  auto path = node->path;
  hide_path_tree();
  set_directory(path);
  this->path_field->request_focus(FocusEvent::Cause::ACTIVATION);
}

std::optional<std::filesystem::path> FileChooser::show_dialog(std::shared_ptr<Window> const &owner, std::string const &title,
                                                              std::filesystem::path const &initial, Options options) {
  auto chooser = make_component<FileChooser>(owner, title, std::move(options));
  chooser->set_modality_type(ModalityType::APPLICATION_MODAL);
  if (not initial.empty()) {
    chooser->set_directory(initial);
  }
  chooser->set_visible(true);
  auto result = chooser->get_selected_path();
  chooser->dispose();
  return result;
}

}
