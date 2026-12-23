#pragma once

// PathField - a TextField for filesystem paths with completion. While the
// field has the focus, typing lists the directory it names: one match fills
// the field (a directory gains its separator), several open a popup under the
// field, and none closes it. Up/Down move the popup selection, Enter takes it,
// Escape closes it. Enter on a closed popup calls the submit handler with the
// typed path; the filter limits the files offered, while directories always
// stay reachable.
//
// The field never touches the filesystem beyond reading directories: a
// missing or unreadable directory simply offers no candidates.

#include <tui++/TextField.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

namespace laf {
class PathFieldUI;
}

class DefaultListModel;
class List;
class Popup;

class PathField: public TextField {
  using base = TextField;

public:
  enum class Kind {
    ANY,
    FILES,
    DIRECTORIES,
  };

  void set_kind(Kind kind);
  Kind get_kind() const {
    return this->kind;
  }

  // The extra file predicate completion applies; directories bypass it.
  void set_filter(std::function<bool(std::filesystem::path const&)> filter);

  // The extension filter convenience (".txt" or "txt"; empty accepts every
  // extension). Directories bypass it too.
  void set_extensions(std::vector<std::string> extensions);

  // The submit callback: Enter with no completion popup open.
  void set_submit_handler(std::function<void(std::filesystem::path const&)> handler);

  std::filesystem::path get_path() const;
  void set_path(std::filesystem::path const& path);

  // The candidates the last completion collected, in display order, and
  // whether their popup is open. Both are for a host that observes the field.
  std::vector<std::filesystem::path> const& get_candidates() const {
    return this->candidates;
  }

  bool is_completion_open() const {
    return this->completion_open;
  }

  ~PathField() override;

protected:
  explicit PathField(int columns = 0);

  void init() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class laf::PathFieldUI;

  void refresh_completion();
  void choose(std::size_t index);
  void hide_completion();
  void move_completion(int delta);
  bool accepts(std::filesystem::path const &path, bool directory) const;

  Kind kind = Kind::ANY;
  std::function<bool(std::filesystem::path const&)> filter;
  std::vector<std::string> extensions;
  std::function<void(std::filesystem::path const&)> submit_handler;

  std::vector<std::filesystem::path> candidates;
  std::shared_ptr<DefaultListModel> candidate_model;
  std::shared_ptr<List> candidate_list;
  std::unique_ptr<Popup> popup;
  bool completion_open = false;
  bool applying = false;
};

}
