// Tests of FileChooser: the directory listing, filters, navigation, the list
// and table views (with sorting), places, selection mapping and Cancel. The
// cases run against temporary directories; the dialog is driven directly
// rather than through its modal show().

#include <tui++/Button.h>
#include <tui++/CellValue.h>
#include <tui++/FileChooser.h>
#include <tui++/Frame.h>
#include <tui++/List.h>
#include <tui++/Screen.h>
#include <tui++/Table.h>
#include <tui++/event/InvocationEvent.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

namespace fs = std::filesystem;

struct TempDir {
  fs::path path;

  TempDir() {
    auto name = "tui++_chooser_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    this->path = fs::temp_directory_path() / name;
    std::error_code error;
    fs::remove_all(this->path, error);
    fs::create_directories(this->path / "alpha", error);
    fs::create_directories(this->path / "beta", error);
    fs::create_directories(this->path / "sub", error);
    fs::create_directories(this->path / "read-only", error);
    auto touch = [&error](fs::path const &path, std::string_view text) {
      auto file = std::fopen(path.string().c_str(), "wb");
      if (file) {
        std::fwrite(text.data(), 1, text.size(), file);
        std::fclose(file);
      }
    };
    touch(this->path / "a.txt", "12345");
    touch(this->path / "b.txt", "1");
    touch(this->path / "c.md", "1234567890");
    touch(this->path / "alpha" / "nested.txt", "x");
    touch(this->path / "sub" / "deep.txt", "x");
    // A read-only directory: listing it must not throw and must not require a
    // writable handle. (On Windows the flag may not prevent listing; the test
    // only requires the call to be safe.)
    auto read_only = this->path / "read-only";
    fs::permissions(read_only, fs::perms::owner_read | fs::perms::owner_exec, fs::perm_options::replace, error);
    touch(read_only / "inside.txt", "x");
  }

  ~TempDir() {
    std::error_code error;
    fs::permissions(this->path / "read-only", fs::perms::all, fs::perm_options::replace, error);
    fs::remove_all(this->path, error);
  }
};

void drain() {
  auto &queue = screen.get_event_queue();
  for (auto i = 0; i < 2000; ++i) {
    auto event = queue.pop(std::chrono::milliseconds(2));
    if (not event) {
      return;
    }
    if (event->id == InvocationEvent::INVOCATION) {
      static_cast<InvocationEvent&>(*event).dispatch();
    }
  }
  CHECK(!"event queue did not drain");
}

std::vector<std::string> names_of(std::vector<fs::path> const &paths) {
  auto names = std::vector<std::string> { };
  for (auto const &path : paths) {
    names.push_back(path.filename().string());
  }
  return names;
}

}

void test_FileChooser() {
  std::fprintf(stderr, "test_FileChooser: listing, modes, sorting, places and cancel\n");
  auto temp = TempDir { };

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  frame->set_visible(true);
  drain();

  auto options = FileChooser::Options { };
  options.favourites = { temp.path / "beta" };
  options.recent = { temp.path / "alpha", temp.path / "beta" };
  auto chooser = make_component<FileChooser>(frame, "Open", options);
  chooser->set_directory(temp.path);
  drain();

  // Directories come first, each group by name; the filter keeps the files by
  // extension and every directory reachable.
  auto names = names_of(chooser->get_entries());
  CHECK(std::find(names.begin(), names.end(), "alpha") != names.end());
  CHECK(std::find(names.begin(), names.end(), "a.txt") != names.end());
  CHECK(std::find(names.begin(), names.end(), "c.md") != names.end());
  CHECK(names.front() == "alpha");

  // Places: favourites first, then recent, de-duplicated.
  CHECK(chooser->get_places().size() == 2);
  CHECK(chooser->get_places()[0] == temp.path / "beta");
  CHECK(chooser->get_places()[1] == temp.path / "alpha");
  chooser->open_place(1);
  CHECK(chooser->get_directory() == temp.path / "alpha");
  CHECK(names_of(chooser->get_entries()) == std::vector<std::string> { "nested.txt" });

  // Navigation through the list: the first row (a directory) opens it.
  chooser->set_directory(temp.path);
  chooser->open_selected();
  CHECK(chooser->get_directory() == temp.path / "alpha");
  chooser->set_directory(temp.path);

  // The extension filter.
  auto filtered = FileChooser::Options { };
  filtered.extensions = { "md" };
  auto md_chooser = make_component<FileChooser>(frame, "Markdown", filtered);
  md_chooser->set_directory(temp.path);
  auto md_names = names_of(md_chooser->get_entries());
  CHECK(std::find(md_names.begin(), md_names.end(), "c.md") != md_names.end());
  CHECK(std::find(md_names.begin(), md_names.end(), "a.txt") == md_names.end());
  CHECK(std::find(md_names.begin(), md_names.end(), "alpha") != md_names.end());

  // Table mode: the header sort reorders the displayed rows and get_entries
  // follows it; a selected displayed row maps back to its file.
  auto table_options = FileChooser::Options { };
  table_options.mode = FileChooser::Mode::TABLE;
  auto table_chooser = make_component<FileChooser>(frame, "Table", table_options);
  table_chooser->set_directory(temp.path);
  CHECK(table_chooser->get_mode() == FileChooser::Mode::TABLE);
  table_chooser->sort_by(0, false);
  auto descending = names_of(table_chooser->get_entries());
  CHECK(descending.front() == "sub");
  table_chooser->sort_by(2, false); // size, largest first
  auto by_size = names_of(table_chooser->get_entries());
  CHECK(by_size.front() == "c.md");
  auto table = table_chooser->get_table();
  CHECK(table->get_sort_key().has_value());
  auto b_row = std::size_t { 0 };
  for (auto row = std::size_t { 0 }; row < table->get_row_count(); ++row) {
    auto text = std::string { };
    format_cell_value(table->get_value_at(row, 0), text);
    if (text == "b.txt") {
      b_row = row;
      break;
    }
  }
  table->select_cell(b_row, 0);
  CHECK(table_chooser->get_selected_path() == temp.path / "b.txt");

  // A file typed into the path field is the choice; a missing path is not.
  table->get_selection_model()->clear_selection();
  table_chooser->get_path_field()->set_path(temp.path / "c.md");
  CHECK(table_chooser->get_selected_path() == temp.path / "c.md");
  table_chooser->get_path_field()->set_path(temp.path / "missing.txt");
  CHECK(not table_chooser->get_selected_path());

  // A read-only directory and a missing one list without throwing.
  table_chooser->set_directory(temp.path / "read-only");
  auto read_only_entries = names_of(table_chooser->get_entries());
  CHECK(std::find(read_only_entries.begin(), read_only_entries.end(), "inside.txt") != read_only_entries.end());
  table_chooser->set_directory(temp.path / "does-not-exist");
  CHECK(table_chooser->get_entries().empty());
  CHECK(table_chooser->get_directory() == temp.path / "does-not-exist");

  // Cancel wins over a selection.
  table_chooser->set_directory(temp.path);
  table->select_cell(0, 0);
  auto cancel = table_chooser->get_button(Dialog::StandardButton::CANCEL);
  CHECK(cancel != nullptr);
  cancel->do_click();
  CHECK(not table_chooser->get_selected_path());

  md_chooser->dispose();
  table_chooser->dispose();
  chooser->dispose();
  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_FileChooser: ok\n");
}
