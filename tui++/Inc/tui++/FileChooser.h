#pragma once

// FileChooser - a modal dialog over a directory: a PathField with completion
// at the top, a places column (favourites and recent directories) on the left,
// and the directory's entries in the middle as a List or as a sortable Table.
// OK dismisses with the selected path, Cancel with nothing.
//
// Both views use the same std::filesystem listing: directories come first,
// the path field's extension filter is applied to files only, and an
// unreadable or missing directory simply lists nothing. The table's "Name",
// "Type" and "Size" columns sort through the table's own sort key; the list
// sorts by name.
//
// The chooser is platform-neutral: it reads std::filesystem and never calls a
// shell. show_dialog() is the one-call form that creates, shows and disposes
// the dialog.

#include <tui++/Dialog.h>
#include <tui++/PathField.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

class DefaultListModel;
class DefaultTableModel;
class List;
class ScrollPane;
class Table;

class FileChooser: public Dialog {
  using base = Dialog;

public:
  enum class Mode {
    LIST,
    TABLE,
  };

  struct Options {
    Mode mode = Mode::LIST;
    bool directories_only = false;
    std::vector<std::string> extensions;
    // An extra file predicate; directories bypass it.
    std::function<bool(std::filesystem::path const&)> filter;
    std::vector<std::filesystem::path> recent;
    std::vector<std::filesystem::path> favourites;

    Options() {
    }
  };

  // The directory the middle view lists and the path field shows.
  void set_directory(std::filesystem::path const &directory);

  std::filesystem::path const& get_directory() const {
    return this->directory;
  }

  // The entries in the order the active view shows them. A table sort is
  // applied to the result.
  std::vector<std::filesystem::path> get_entries() const;

  // The chosen path: the selected file, a selected directory in
  // directories-only mode, or a file typed into the path field. Nothing after
  // Cancel.
  std::optional<std::filesystem::path> get_selected_path() const;

  // Opens the selected entry: a directory becomes the current directory, a
  // file goes into the path field.
  void open_selected();

  void set_mode(Mode mode);

  Mode get_mode() const {
    return this->mode;
  }

  // The table sort; in list mode only name sorting applies.
  void sort_by(int column, bool ascending = true);

  // The recent and favourite directories of the places column, favourite
  // first, de-duplicated.
  void set_places(std::vector<std::filesystem::path> recent, std::vector<std::filesystem::path> favourites);

  std::vector<std::filesystem::path> const& get_places() const {
    return this->places;
  }

  // Navigates to a place by index (the places list's click gesture).
  void open_place(std::size_t index);

  // The parts, for a host that drives or styles them.
  std::shared_ptr<PathField> const& get_path_field() const {
    return this->path_field;
  }

  std::shared_ptr<List> const& get_list() const {
    return this->list;
  }

  std::shared_ptr<Table> const& get_table() const {
    return this->table;
  }

  // The one-call form: shows a modal chooser over `owner`'s frame, waits for
  // it to close and returns its choice.
  static std::optional<std::filesystem::path> show_dialog(std::shared_ptr<Window> const &owner, std::string const &title,
                                                          std::filesystem::path const &initial = { }, Options options = Options());

protected:
  FileChooser(std::shared_ptr<Window> const &owner, std::string const &title, Options options);

  void init() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  struct Entry {
    std::filesystem::path path;
    std::string name;
    bool directory = false;
    std::uintmax_t size = 0;
  };

  void refresh();
  void rebuild_models();
  void activate_list();
  void activate_places();

  std::optional<Entry> selected_entry() const;
  bool accepts(Entry const &entry) const;

  Options options;
  std::filesystem::path directory;
  std::vector<Entry> entries;
  std::vector<std::filesystem::path> places;
  Mode mode;

  std::shared_ptr<PathField> path_field;
  std::shared_ptr<DefaultListModel> list_model;
  std::shared_ptr<List> list;
  std::shared_ptr<ScrollPane> list_scroll;
  std::shared_ptr<DefaultTableModel> table_model;
  std::shared_ptr<Table> table;
  std::shared_ptr<ScrollPane> table_scroll;
  std::shared_ptr<DefaultListModel> places_model;
  std::shared_ptr<List> places_list;
};

}
