#include <tui++/FileChooser.h>

#include <tui++/BorderLayout.h>
#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/Panel.h>
#include <tui++/ScrollPane.h>
#include <tui++/Table.h>
#include <tui++/CellValue.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <system_error>
#include <utility>

namespace tui {

namespace {

std::string size_text(std::uintmax_t size) {
  return std::to_string(size);
}

}

FileChooser::FileChooser(std::shared_ptr<Window> const &owner, std::string const &title, Options options) :
    base(owner, title, ModalityType::MODELESS), options(std::move(options)), mode(this->options.mode) {
}

void FileChooser::init() {
  base::init();
  set_buttons(ButtonSet::OK_CANCEL);

  this->path_field = make_component<PathField>(24);
  this->path_field->set_extensions(this->options.extensions);
  this->path_field->set_kind(this->options.directories_only ? PathField::Kind::DIRECTORIES : PathField::Kind::FILES);
  this->path_field->set_submit_handler([this](std::filesystem::path const &path) {
    auto error = std::error_code { };
    if (std::filesystem::is_directory(path, error)) {
      set_directory(path);
    } else {
      this->path_field->set_path(path);
    }
  });

  this->list_model = std::make_shared<DefaultListModel>();
  this->list = make_component<List>(this->list_model);
  this->list->add_listener([this](ActionEvent &) {
    activate_list();
  });
  this->list_scroll = make_component<ScrollPane>();
  this->list_scroll->set_viewport_view(this->list);

  this->table_model = std::make_shared<DefaultTableModel>();
  this->table = make_component<Table>();
  this->table->set_model(this->table_model);
  this->table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 20, { } },
      { "Type", 10, { } },
      { "Size", 10, { } },
  }));
  this->table->set_row_selection_enabled(true);
  this->table_scroll = make_component<ScrollPane>();
  this->table_scroll->set_viewport_view(this->table);

  auto view_host = make_component<Panel>();
  view_host->set_layout(std::make_shared<BorderLayout>());
  view_host->add(this->list_scroll, BorderLayout::CENTER);
  view_host->add(this->table_scroll, BorderLayout::CENTER);
  this->table_scroll->set_visible(this->mode == Mode::TABLE);
  this->list_scroll->set_visible(this->mode == Mode::LIST);

  this->places_model = std::make_shared<DefaultListModel>();
  this->places_list = make_component<List>(this->places_model);
  this->places_list->add_listener([this](ActionEvent &) {
    activate_places();
  });
  auto places_panel = make_component<Panel>();
  places_panel->set_layout(std::make_shared<BorderLayout>());
  places_panel->set_preferred_size(Dimension { 18, 12 });
  places_panel->add(this->places_list, BorderLayout::CENTER);

  auto content = make_component<Panel>();
  content->set_layout(std::make_shared<BorderLayout>());
  content->set_preferred_size(Dimension { 60, 16 });
  content->add(this->path_field, BorderLayout::NORTH);
  content->add(places_panel, BorderLayout::WEST);
  content->add(view_host, BorderLayout::CENTER);
  add(content);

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
  if (not this->options.extensions.empty()) {
    auto extension = entry.path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
      return char(std::tolower(c));
    });
    auto normalized = this->options.extensions;
    for (auto &candidate : normalized) {
      if (not candidate.empty() and candidate.front() != '.') {
        candidate.insert(candidate.begin(), '.');
      }
      std::transform(candidate.begin(), candidate.end(), candidate.begin(), [](unsigned char c) {
        return char(std::tolower(c));
      });
    }
    if (std::ranges::find(normalized, extension) == normalized.end()) {
      return false;
    }
  }
  return not this->options.filter or this->options.filter(entry.path);
}

void FileChooser::set_directory(std::filesystem::path const &directory) {
  this->directory = directory.empty() ? std::filesystem::current_path() : directory;
  this->path_field->set_path(this->directory);
  refresh();
}

void FileChooser::refresh() {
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
    return left.name < right.name;
  });
  rebuild_models();
}

void FileChooser::rebuild_models() {
  auto items = std::vector<std::string> { };
  items.reserve(this->entries.size());
  auto rows = std::vector<std::vector<CellValue>> { };
  rows.reserve(this->entries.size());
  for (auto const &entry : this->entries) {
    items.push_back(entry.directory ? entry.name + "/" : entry.name);
    rows.push_back({ entry.name, entry.directory ? CellValue("Directory") : CellValue("File"),
                     entry.directory ? CellValue { } : CellValue(entry.size) });
  }
  this->list_model->set_items(std::move(items));
  this->table_model->set_rows(std::move(rows));
  this->list->set_selected_index(this->entries.empty() ? std::nullopt : std::optional<std::size_t> { 0 });
  if (not this->entries.empty()) {
    this->table->select_cell(0, 0);
  }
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
    auto text = std::string { };
    format_cell_value(this->table->get_value_at(row, 0), text);
    if (auto found = std::ranges::find_if(this->entries, [&text](Entry const &entry) {
          return entry.name == text;
        }); found != this->entries.end()) {
      result.push_back(found->path);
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
  auto text = std::string { };
  format_cell_value(this->table->get_value_at(cell->row, 0), text);
  for (auto const &entry : this->entries) {
    if (entry.name == text) {
      return entry;
    }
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
  if (this->list_scroll) {
    this->list_scroll->set_visible(mode == Mode::LIST);
  }
  if (this->table_scroll) {
    this->table_scroll->set_visible(mode == Mode::TABLE);
  }
}

void FileChooser::sort_by(int column, bool ascending) {
  if (this->mode == Mode::TABLE) {
    this->table->set_sort_key(Table::SortKey { std::size_t(std::max(0, column)), ascending });
    return;
  }
  std::ranges::sort(this->entries, [ascending](Entry const &left, Entry const &right) {
    if (left.directory != right.directory) {
      return left.directory > right.directory;
    }
    return ascending ? left.name < right.name : left.name > right.name;
  });
  rebuild_models();
}

void FileChooser::set_places(std::vector<std::filesystem::path> recent, std::vector<std::filesystem::path> favourites) {
  this->places.clear();
  auto add = [this](std::filesystem::path const &path) {
    if (path.empty() or std::ranges::find(this->places, path) != this->places.end()) {
      return;
    }
    this->places.push_back(path);
  };
  for (auto const &path : favourites) {
    add(path);
  }
  for (auto const &path : recent) {
    add(path);
  }
  auto items = std::vector<std::string> { };
  items.reserve(this->places.size());
  for (auto const &path : this->places) {
    items.push_back(path.string());
  }
  this->places_model->set_items(std::move(items));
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
