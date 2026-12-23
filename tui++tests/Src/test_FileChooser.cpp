// Tests of FileChooser: the directory listing, extension filters, navigation,
// the list and table views (with sorting), places, selection mapping and
// Cancel. The cases run against temporary directories; the dialog is driven
// directly rather than through its modal show().

#include <tui++/Button.h>
#include <tui++/CellValue.h>
#include <tui++/DropDownButton.h>
#include <tui++/FileChooser.h>
#include <tui++/Frame.h>
#include <tui++/List.h>
#include <tui++/PathField.h>
#include <tui++/Screen.h>
#include <tui++/Table.h>
#include <tui++/Window.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/FileChooserUI.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/util/PaintSnapshot.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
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
  CHECK(not "event queue did not drain");
}

std::vector<std::string> names_of(std::vector<fs::path> const &paths) {
  auto names = std::vector<std::string> { };
  for (auto const &path : paths) {
    names.push_back(path.filename().string());
  }
  return names;
}

std::shared_ptr<Event> dispatch_key(std::shared_ptr<Window> const &window, KeyEvent::KeyCode code, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(window, KeyEvent::KEY_PRESSED, code, modifiers);
  auto event = screen.get_event_queue().pop();
  window->dispatch_event(*event);
  drain();
  return event;
}

std::pair<int, int> find_text(util::PaintSnapshot const &snapshot, std::string_view text) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x + int(text.size()) <= size.width; ++x) {
      auto match = true;
      for (auto k = std::size_t { 0 }; k < text.size(); ++k) {
        if (snapshot.at(x + int(k), y).glyph != std::string(1, text[k])) {
          match = false;
          break;
        }
      }
      if (match) {
        return { x, y };
      }
    }
  }
  return { -1, -1 };
}

bool has_glyph(util::PaintSnapshot const &snapshot, std::string_view glyph) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      if (snapshot.at(x, y).glyph == glyph) {
        return true;
      }
    }
  }
  return false;
}

// Whether the title's free space is split evenly between the pane's corners,
// up to the cell an odd gap leaves over.
bool title_is_centered(util::PaintSnapshot const &snapshot, std::string_view title) {
  auto [x, y] = find_text(snapshot, title);
  if (x < 0) {
    return false;
  }
  auto left = x;
  while (left > 0 and snapshot.at(left, y).glyph != "┌") {
    --left;
  }
  auto right = x;
  auto width = snapshot.get_size().width;
  while (right + 1 < width and snapshot.at(right, y).glyph != "┐") {
    ++right;
  }
  auto left_gap = x - left;
  auto right_gap = right - (x + int(title.size()));
  return std::max(left_gap, right_gap) - std::min(left_gap, right_gap) <= 1;
}

}

void test_FileChooser() {
  std::fprintf(stderr, "test_FileChooser: listing, filters, modes, sorting, places and cancel\n");
  auto temp = TempDir { };

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  frame->set_visible(true);
  drain();

  auto options = FileChooser::Options { };
  options.mode = FileChooser::Mode::LIST;
  options.favourites = { temp.path / "beta" };
  options.recent = { temp.path / "alpha", temp.path / "beta" };
  auto chooser = make_component<FileChooser>(frame, "Open", options);
  chooser->set_directory(temp.path);
  chooser->set_visible(true);
  drain();

  // The Places and Files titles are centered in their panes' top lines.
  auto snapshot = util::PaintSnapshot::capture(screen.get_size());
  CHECK(title_is_centered(snapshot, "Places"));
  CHECK(title_is_centered(snapshot, "Files"));
  // The split hides its divider; the one-touch arrows sit on the pane borders.
  CHECK(has_glyph(snapshot, "◂"));
  CHECK(has_glyph(snapshot, "▸"));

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

  // Going up selects the directory left behind, so Enter opens it again.
  chooser->open_parent();
  CHECK(chooser->get_directory() == temp.path);
  chooser->open_selected();
  CHECK(chooser->get_directory() == temp.path / "alpha");

  // Navigation through the list: the first row (a directory) opens it.
  chooser->set_directory(temp.path);
  chooser->open_selected();
  CHECK(chooser->get_directory() == temp.path / "alpha");
  chooser->set_directory(temp.path);

  // The path tree popup stays closed until its arrow asks for it and closes
  // again when navigation moves the dialog.
  CHECK(not chooser->is_path_tree_visible());
  chooser->set_directory(temp.path / "alpha");
  CHECK(not chooser->is_path_tree_visible());
  chooser->set_directory(temp.path);

  // A sort keeps the selected path.
  auto sorted_entries = chooser->get_entries();
  auto b_index = std::size_t(std::distance(sorted_entries.begin(), std::ranges::find(sorted_entries, temp.path / "b.txt")));
  chooser->get_list()->set_selected_index(b_index);
  chooser->sort_by(0, false);
  CHECK(chooser->get_selected_path() == temp.path / "b.txt");

  // The files pane shows the active mode's view; the other one is unmounted.
  CHECK(chooser->get_list()->get_width() > 0);
  chooser->set_mode(FileChooser::Mode::TABLE);
  drain();
  CHECK(chooser->get_table()->get_width() > 0);
  chooser->set_mode(FileChooser::Mode::LIST);
  drain();
  CHECK(chooser->get_list()->get_width() > 0);

  // The extension filter and the appended all-files choice.
  auto filtered = FileChooser::Options { };
  filtered.filters = { { "", { "md" } } };
  auto md_chooser = make_component<FileChooser>(frame, "Markdown", filtered);
  md_chooser->set_directory(temp.path);
  auto md_names = names_of(md_chooser->get_entries());
  CHECK(std::find(md_names.begin(), md_names.end(), "c.md") != md_names.end());
  CHECK(std::find(md_names.begin(), md_names.end(), "a.txt") == md_names.end());
  CHECK(std::find(md_names.begin(), md_names.end(), "alpha") != md_names.end());
  md_chooser->set_filter(1);
  auto all_names = names_of(md_chooser->get_entries());
  CHECK(std::find(all_names.begin(), all_names.end(), "a.txt") != all_names.end());
  md_chooser->set_filter(0);
  auto filtered_names = names_of(md_chooser->get_entries());
  CHECK(std::find(filtered_names.begin(), filtered_names.end(), "a.txt") == filtered_names.end());

  // Folder mode drops the Size column: a directory has no size to compare.
  auto folder_options = FileChooser::Options { };
  folder_options.directories_only = true;
  auto folder_chooser = make_component<FileChooser>(frame, "Folder", folder_options);
  folder_chooser->set_directory(temp.path);
  CHECK(folder_chooser->get_table()->get_column_count() == 2);
  CHECK(folder_chooser->get_table()->get_model_column(1) == 2);

  // Table mode: the header sort reorders the displayed rows and get_entries
  // follows it; a selected displayed row maps back to its file.
  auto table_options = FileChooser::Options { };
  table_options.mode = FileChooser::Mode::TABLE;
  auto table_chooser = make_component<FileChooser>(frame, "Table", table_options);
  table_chooser->set_directory(temp.path);
  CHECK(table_chooser->get_mode() == FileChooser::Mode::TABLE);
  auto table = table_chooser->get_table();
  auto const &first_value = table->get_value_at(0, 0);
  CHECK(std::string(table->get_text_at(0, 0, first_value)) == "alpha/");
  CHECK(not table->is_cell_editable(0, 0));
  CHECK(std::string(table->get_text_at(0, 2, table->get_value_at(0, 2))).size() == 16);
  table_chooser->sort_by(0, false);
  auto descending = names_of(table_chooser->get_entries());
  CHECK(descending.front() == "sub");
  table_chooser->sort_by(1, false); // size, largest first
  auto by_size = names_of(table_chooser->get_entries());
  CHECK(by_size.front() == "c.md");
  CHECK(std::string(table->get_text_at(0, 1, table->get_value_at(0, 1))) == "10 B");
  CHECK(table->get_sort_key().has_value());
  auto b_row = std::size_t { 0 };
  for (auto row = std::size_t { 0 }; row < table->get_row_count(); ++row) {
    auto const &value = table->get_value_at(row, 0);
    auto text = std::string(table->get_text_at(row, 0, value));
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

  // The path field's Enter submits the typed path through the UI delegate;
  // Alt+Up runs the UI-installed parent action.
  CHECK(chooser->get_ui());
  CHECK(chooser->is_showing());
  chooser->get_path_field()->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(chooser->get_path_field()->is_focus_owner());
  chooser->get_path_field()->set_path(temp.path / "alpha");
  drain();
  dispatch_key(chooser, KeyEvent::VK_ENTER);
  drain();
  CHECK(chooser->get_path_field()->is_focus_owner());
  auto error = std::error_code { };
  CHECK(fs::equivalent(chooser->get_directory(), temp.path / "alpha", error));
  chooser->set_directory(temp.path / "alpha");
  chooser->get_path_field()->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  dispatch_key(chooser, KeyEvent::VK_UP, InputEvent::ALT_DOWN);
  drain();
  CHECK(chooser->get_directory() == temp.path);

  // The path arrow opens the ancestor tree; a live UI reinstall keeps the
  // popup's dismissal wired to the new delegate.
  chooser->set_directory(temp.path);
  drain();
  auto path_combo = chooser->get_path_field()->get_parent();
  CHECK(path_combo);
  auto path_button = std::shared_ptr<DropDownButton> { };
  for (auto const &child : path_combo->get_components()) {
    if (auto button = std::dynamic_pointer_cast<DropDownButton>(child)) {
      path_button = button;
    }
  }
  CHECK(path_button);
  auto open_tree = MousePressEvent { path_button, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, false };
  path_button->dispatch_event(open_tree);
  drain();
  CHECK(chooser->is_path_tree_visible());
  laf::update_ui_tree(*chooser);
  CHECK(chooser->is_path_tree_visible());
  auto outside = MousePressEvent { chooser->get_path_field(), MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, false };
  screen.notify_listeners(outside);
  drain();
  CHECK(not chooser->is_path_tree_visible());

  // The reinstalled delegate still answers the parent shortcut.
  chooser->set_directory(temp.path / "alpha");
  chooser->get_path_field()->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  dispatch_key(chooser, KeyEvent::VK_UP, InputEvent::ALT_DOWN);
  drain();
  CHECK(chooser->get_directory() == temp.path);

  md_chooser->dispose();
  folder_chooser->dispose();
  table_chooser->dispose();
  chooser->dispose();
  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_FileChooser: ok\n");
}
