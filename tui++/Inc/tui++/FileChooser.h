#pragma once

// FileChooser - a modal dialog over a directory: a PathField with completion
// at the top, a filter combo of the caller's extension groups beside it, and a
// draggable split below it holding the places column (favourites and recent
// directories) and the directory's entries as a List or a sortable Table. Each
// pane is framed and titled.
// The Up button and Alt+Up/Backspace go to the parent directory; the path's
// arrow (the combo box's own DropDownButton) opens an ancestor tree up to the
// filesystem root; OK dismisses with the selected path, Cancel with nothing.
//
// Both views use the same std::filesystem listing: directories come first,
// the active filter's extensions apply to files only, and an unreadable or
// missing directory simply lists nothing. The table's "Name", "Size" and
// "Modified" columns sort through the table's own sort key; a
// directories-only chooser leaves "Size" out. The list sorts by name. A
// directory is marked by a trailing '/' in both views.
//
// The chooser is platform-neutral: it reads std::filesystem and never calls a
// shell. show_dialog() is the one-call form that creates, shows and disposes
// the dialog.

#include <tui++/Dialog.h>
#include <tui++/PathField.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

class ComboBox;
class DefaultListModel;
class DefaultTableModel;
class DropDownButton;
class IconButton;
class List;
class Popup;
class ScrollPane;
class Table;
class Tree;

namespace laf {
class FileChooserUI;
}

class FileChooser: public Dialog {
  using base = Dialog;

public:
  enum class Mode {
    LIST,
    TABLE,
  };

  ~FileChooser() override;

  // One selectable extension filter. `label` is a translation key; an empty
  // label shows the extension patterns as data, or "All files" when the
  // extensions are empty. An empty extensions list matches every file.
  struct Filter {
    std::string label;
    std::vector<std::string> extensions;
  };

  struct Options {
    // The initial view: the table carries the size and date columns, so it is
    // the one a caller gets without asking.
    Mode mode = Mode::TABLE;
    bool directories_only = false;
    // The selectable filters; the first is active when the dialog opens. The
    // chooser appends an all-files entry when none of them is one.
    std::vector<Filter> filters;
    // An extra file predicate; directories bypass it.
    std::function<bool(std::filesystem::path const&)> predicate;
    std::vector<std::filesystem::path> recent;
    std::vector<std::filesystem::path> favourites;

    Options() {
    }
  };

  // The directory the middle view lists and the path field shows. The previous
  // directory is selected when the new listing carries it.
  void set_directory(std::filesystem::path const &directory);

  std::filesystem::path const& get_directory() const {
    return this->directory;
  }

  // Navigates to the parent directory; a root stays put.
  void open_parent();

  // Selects a filter by index: the caller's filters in order, with the
  // all-files entry the chooser appended when none of them was one. Refreshes
  // the listing.
  void set_filter(std::size_t index);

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

  // The popup tree of the path's ancestors, a node per directory up to the
  // filesystem root. It is opened by the arrow beside the path field.
  bool is_path_tree_visible() const;

  std::shared_ptr<List> const& get_list() const {
    return this->list;
  }

  std::shared_ptr<Table> const& get_table() const {
    return this->table;
  }

  std::shared_ptr<laf::FileChooserUI> get_ui() const;

  // The one-call form: shows a modal chooser over `owner`'s frame, waits for
  // it to close and returns its choice.
  static std::optional<std::filesystem::path> show_dialog(std::shared_ptr<Window> const &owner, std::string const &title,
                                                          std::filesystem::path const &initial = { }, Options options = Options());

protected:
  FileChooser(std::shared_ptr<Window> const &owner, std::string const &title, Options options);

  void init() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class laf::FileChooserUI;

  struct Entry {
    std::filesystem::path path;
    std::string name;
    bool directory = false;
    std::uintmax_t size = 0;
    std::int64_t modified = 0;
  };

  void refresh(std::filesystem::path const &preferred = { });
  void rebuild_models(std::filesystem::path const &preferred = { });
  void select_path(std::filesystem::path const &path);
  void show_path_tree();
  void hide_path_tree();
  void activate_path_tree();

  std::optional<Entry> selected_entry() const;
  bool accepts(Entry const &entry) const;

  Options options;
  std::filesystem::path directory;
  std::vector<Entry> entries;
  // The caller's filters plus the appended all-files one; each filter's
  // extensions are normalized to a leading dot and lowercase in init().
  std::vector<Filter> filters;
  std::size_t filter_index = 0;
  std::vector<std::filesystem::path> places;
  // Aligned with `places`: true for a favourite, false for a recent entry.
  std::vector<bool> place_favourite;
  Mode mode;

  std::shared_ptr<PathField> path_field;
  std::shared_ptr<IconButton> up_button;
  std::shared_ptr<DropDownButton> path_button;
  std::shared_ptr<ComboBox> filter_combo;
  std::shared_ptr<Tree> path_tree;
  std::shared_ptr<ScrollPane> path_tree_scroll;
  std::unique_ptr<Popup> path_popup;
  std::shared_ptr<DefaultListModel> list_model;
  std::shared_ptr<List> list;
  // The one viewport both modes share; its view is the list or the table.
  std::shared_ptr<ScrollPane> entries_scroll;
  std::shared_ptr<DefaultTableModel> table_model;
  std::shared_ptr<Table> table;
  std::shared_ptr<DefaultListModel> places_model;
  std::shared_ptr<List> places_list;
  std::shared_ptr<ScrollPane> places_scroll;
};

}
