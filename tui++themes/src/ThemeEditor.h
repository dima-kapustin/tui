#pragma once

#include "ThemeActions.h"
#include "ThemeTreeModel.h"

#include <tui++/Frame.h>
#include <tui++/Rectangle.h>
#include <tui++/theme/ThemeDocument.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace tui {
class ButtonGroup;
class Component;
class MouseEvent;
class PopupMenu;
class ScrollPane;
class TreeTable;
}

namespace editor {

class PreviewRegistry;
class StatusLine;
class ThemeRowHover;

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

  // Installs the edited document as the editor's own theme. Edits before this
  // only refresh the preview samples.
  void apply_edited_theme();

private:
  ThemeEditor(std::string backend, std::shared_ptr<std::string> requested_backend, std::string theme_name);

  void build_ui();
  void build_menu();
  void install_model();
  void set_show_inherited(bool value);
  void refresh_previews();
  void apply_metric_sizes();
  void refresh_status();
  void save();
  void save_as();
  void reload();
  void expand_all(bool expanded);
  void override_selected();
  void revert_selected();
  void clear_selected();
  bool confirm_discard();
  void add_selected_property();
  void add_block_to_selected(std::string name);
  void remove_block_from_selected(std::string name);
  void add_declaration(std::string kind);
  void remove_declaration();
  void rename_declaration();
  void rebuild_context_menu(int x, int y);
  void update_row_hover(int x, int y);
  void set_row_hover(int row);
  bool handle_row_action(int x, int y);
  void perform_row_action(RowAction action);
  std::vector<std::string> declaration_references(std::string const &name) const;
  std::shared_ptr<ThemeItemNode> selected_item() const;
  std::shared_ptr<ThemeItemNode> selected_component() const;
  void forward_preview_mouse(tui::MouseEvent &e);
  void clear_preview_hover();
  void apply_structural_change(std::string message);
  std::string status_text() const;
  bool load_document(std::string name);

  std::string backend;
  std::string theme_name;
  std::string path;
  std::string message = "Ready";
  bool dirty = false;
  bool show_inherited = false;

  std::shared_ptr<std::string> requested_backend;
  std::shared_ptr<tui::Frame> frame;
  std::shared_ptr<tui::ScrollPane> scroll;
  std::shared_ptr<tui::TreeTable> table;
  std::shared_ptr<tui::PopupMenu> context_menu;
  std::shared_ptr<ThemeTreeModel> model;
  std::map<std::string, RemovedProperty> removed_properties;
  std::shared_ptr<ThemeRowHover> row_hover;
  std::shared_ptr<PreviewRegistry> previews;
  std::shared_ptr<tui::ThemeDocument> document;
  std::shared_ptr<StatusLine> status;
  std::shared_ptr<tui::ButtonGroup> laf_group;
  std::weak_ptr<tui::Component> preview_hover;
  tui::Rectangle preview_hover_cell;
};

}
