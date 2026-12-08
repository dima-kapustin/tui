#pragma once

#include <tui++/Frame.h>
#include <tui++/theme/ThemeDocument.h>

#include <memory>
#include <string>

namespace tui {
class ButtonGroup;
class TreeTable;
}

namespace editor {

class PreviewRegistry;
class StatusLine;
class ThemeTreeModel;

class ThemeEditor: public std::enable_shared_from_this<ThemeEditor> {
public:
  static std::shared_ptr<ThemeEditor> build(std::string backend, std::shared_ptr<std::string> requested_backend, std::string theme_name);

  // Applies a backend switch after Terminal::set_type: loads the matching
  // theme file, rebuilds the tree and re-measures the previews.
  void set_backend(std::string backend);

  std::shared_ptr<tui::Frame> get_frame() const {
    return this->frame;
  }

  void load_theme(std::string name);

private:
  ThemeEditor(std::string backend, std::shared_ptr<std::string> requested_backend, std::string theme_name);

  void build_ui();
  void build_menu();
  void install_model();
  void apply_theme();
  void apply_metric_sizes();
  void refresh_status();
  void save();
  void reload();
  void expand_all(bool expanded);
  std::string status_text() const;
  bool load_document(std::string name);

  std::string backend;
  std::string theme_name;
  std::string path;
  std::string message = "Ready";
  bool dirty = false;

  std::shared_ptr<std::string> requested_backend;
  std::shared_ptr<tui::Frame> frame;
  std::shared_ptr<tui::TreeTable> table;
  std::shared_ptr<ThemeTreeModel> model;
  std::shared_ptr<PreviewRegistry> previews;
  std::shared_ptr<tui::ThemeDocument> document;
  std::shared_ptr<StatusLine> status;
  std::shared_ptr<tui::ButtonGroup> laf_group;
};

}
