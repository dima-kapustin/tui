#pragma once

#include "Catalog.h"

#include <tui++/lookandfeel/LiveSwitch.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace tui {
class ButtonGroup;
class Frame;
class KeyEvent;
class Menu;
class MenuBar;
class Panel;
class ScrollPane;
class SplitPane;
class Tree;
}

namespace demo {

class DemoPage;
class TextLine;

class DemoApp {
public:
  static std::shared_ptr<DemoApp> build(std::string backend, std::string theme_name);

  std::shared_ptr<tui::Frame> get_frame() const {
    return this->frame;
  }

  std::string const &get_backend() const {
    return this->backend;
  }

  // Selects a page by id (the tree row follows). False when the id is unknown.
  bool show_page(std::string const &id);

  // The host calls this before Terminal::set_type: the page must let go of
  // dialogs, devices and screen listeners first.
  void prepare_backend_switch();

  // Called after Terminal::set_type and the theme reload. Rebuilds the page
  // (or reapplies its metrics), its menus and the divider size.
  void set_backend(std::string backend);

  // Called after the theme was loaded into the look-and-feel.
  void apply_theme(std::string name);

  // Reinstalls the tree's face and the pane borders after a frame-wide
  // update_ui_tree walk: the walk resets the viewport to its generic theme
  // color and rebuilds the split's panes, so both must read the new theme.
  void refresh_theme_overrides();

  std::optional<std::string> take_backend_request();
  std::optional<std::string> take_theme_request();

private:
  DemoApp(std::string backend, std::string theme_name);

  void build_ui();
  void build_tree();
  void show_page_index(size_t index);
  void rebuild_menu_bar();
  void open_file();
  void update_title();
  void update_description();
  void apply_divider_size();
  void apply_tree_face();
  void apply_pane_borders();

  std::shared_ptr<DemoPage> active_page() const {
    return this->active;
  }

  Catalog catalog;
  std::string backend;
  std::string theme_name;
  std::filesystem::path last_directory;

  std::shared_ptr<tui::Frame> frame;
  std::shared_ptr<tui::SplitPane> split;
  std::shared_ptr<tui::Tree> tree;
  std::shared_ptr<tui::Panel> tree_panel;
  std::shared_ptr<tui::ScrollPane> tree_scroll;
  std::shared_ptr<TextLine> description;

  std::unordered_map<std::string, std::shared_ptr<DemoPage>> pages;
  std::shared_ptr<DemoPage> active;
  size_t active_index = size_t(-1);

  tui::laf::LookAndFeelMenu laf_choice;
  std::shared_ptr<tui::ButtonGroup> theme_group;
  std::shared_ptr<tui::ButtonGroup> language_group;

  std::optional<std::string> requested_backend;
  std::optional<std::string> requested_theme;
};

}
