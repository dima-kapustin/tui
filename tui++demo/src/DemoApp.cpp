#include "DemoApp.h"

#include "DemoPage.h"
#include "MenuUtil.h"
#include "TextLine.h"
#include "ThemeFiles.h"

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/FileChooser.h>
#include <tui++/Frame.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/KeyStroke.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuSelectionManager.h>
#include <tui++/Messages.h>
#include <tui++/Panel.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/SplitPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/Tree.h>
#include <tui++/border/TitledBorder.h>
#include <tui++/event/InputEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/TreeSelectionEvent.h>
#include <tui++/event/WindowEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/tree/DefaultTreeModel.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

using namespace tui;

namespace tui::demo {

namespace {

std::filesystem::path home_directory() {
  if (auto const *home = std::getenv("HOME"); home and *home) {
    return home;
  }
  if (auto const *profile = std::getenv("USERPROFILE"); profile and *profile) {
    return profile;
  }
  return std::filesystem::current_path();
}

}

DemoApp::DemoApp(std::string backend, std::string theme_name) :
    catalog(make_catalog()),
    backend(std::move(backend)),
    theme_name(std::move(theme_name)),
    last_directory(std::filesystem::current_path()) {
}

std::shared_ptr<DemoApp> DemoApp::build(std::string backend, std::string theme_name) {
  auto app = std::shared_ptr<DemoApp>(new DemoApp(std::move(backend), std::move(theme_name)));
  app->build_ui();
  return app;
}

void DemoApp::build_ui() {
  this->frame = make_component<Frame>();
  this->frame->add_listener([](WindowEvent &e) {
    if (e.id == WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  this->frame->set_name("demo frame");
  this->frame->set_size(screen.get_size());

  auto content = this->frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  this->split = make_component<SplitPane>();
  this->split->set_name("demo split");
  this->split->set_orientation(Orientation::HORIZONTAL);
  this->split->set_one_touch_expandable(true);
  // The window's extra width goes to the demo; the tree keeps its width.
  this->split->set_resize_weight(0.0);
  content->add(this->split, BorderLayout::CENTER);

  auto left = make_component<Panel>();
  left->set_name("component list");
  left->set_layout(std::make_shared<BorderLayout>());

  this->tree = make_component<Tree>();
  this->tree->set_name("component tree");
  auto pane = make_component<ScrollPane>();
  pane->set_name("component tree scroll");
  pane->set_horizontal_scroll_bar_policy(ScrollPane::HORIZONTAL_SCROLLBAR_NEVER);
  pane->set_viewport_view(this->tree);
  left->add(pane, BorderLayout::CENTER);
  this->tree_panel = left;
  this->tree_scroll = pane;

  this->description = make_component<TextLine>();
  this->description->set_name("page description");
  left->add(this->description, BorderLayout::SOUTH);
  apply_tree_face();

  this->split->set_left_component(left);

  this->frame->add_listener([this](KeyEvent &e) {
    if (not this->active or (e.id != KeyEvent::KEY_PRESSED and e.id != KeyEvent::KEY_TYPED)) {
      return;
    }
    auto focus = KeyboardFocusManager::single->get_focus_owner();
    auto inside = false;
    for (auto component = focus; component; component = component->get_parent()) {
      if (component == this->active) {
        inside = true;
        break;
      }
    }
    if (not inside) {
      return;
    }
    if (this->active->handle_key(e)) {
      e.consume();
    }
  });

  build_tree();
  this->frame->set_visible(true);
  apply_divider_size();
  this->tree->request_focus(FocusEvent::Cause::ACTIVATION);
  // build_tree() selects the startup page before the viewport has its final
  // size, and that early scroll leaves the tree offset; the selected page is
  // the first leaf, so show the tree from its top.
  if (auto viewport = this->tree_scroll->get_viewport()) {
    viewport->set_view_position(0, 0);
  }
}

void DemoApp::build_tree() {
  this->tree->set_model(std::make_shared<DefaultTreeModel>(this->catalog.root));
  // The catalog shares one root only to hold the categories together; the
  // browser starts at the categories themselves.
  this->tree->set_root_visible(false);
  this->tree->set_expanded(this->catalog.root, true);
  for (auto i = size_t { 0 }; i != this->catalog.root->get_child_count(); ++i) {
    this->tree->set_expanded(this->catalog.root->get_child(i), true);
  }
  // A page that carries child pages (Table) opens with them visible.
  for (auto const &entry : this->catalog.pages) {
    if (entry.node and entry.node->get_child_count() > 0) {
      this->tree->set_expanded(entry.node, true);
    }
  }

  this->tree->get_selection_model()->add_listener([this](TreeSelectionEvent &e) {
    if (not e.new_node) {
      return;
    }
    if (auto found = this->catalog.node_page.find(e.new_node.get()); found != this->catalog.node_page.end()) {
      show_page_index(found->second);
    }
  });

  show_page(this->catalog.default_page);
}

bool DemoApp::show_page(std::string const &id) {
  auto found = std::find_if(this->catalog.pages.begin(), this->catalog.pages.end(),
                            [&id](PageEntry const &entry) {
                              return entry.id == id;
                            });
  if (found == this->catalog.pages.end()) {
    return false;
  }
  auto index = size_t(std::distance(this->catalog.pages.begin(), found));
  auto row = this->tree->get_row_for_node(found->node);
  if (row < 0) {
    return false;
  }
  this->tree->select_row(size_t(row));
  show_page_index(index);
  return true;
}

void DemoApp::show_page_index(size_t index) {
  if (index == this->active_index or index >= this->catalog.pages.size()) {
    return;
  }

  // Whether the page being replaced owns the keyboard focus; if it does, the
  // tree takes the focus back after the swap.
  auto focus_in_page = false;
  for (auto component = KeyboardFocusManager::single->get_focus_owner(); component; component = component->get_parent()) {
    if (component == this->active) {
      focus_in_page = true;
      break;
    }
  }

  MenuSelectionManager::single->clear_selected_path();
  if (this->active) {
    this->active->deactivate();
  }
  this->frame->get_root_pane()->set_default_dutton(nullptr);
  this->split->set_right_component(nullptr);

  auto &entry = this->catalog.pages[index];
  auto &page = this->pages[entry.id];
  if (not page) {
    page = entry.make();
    page->set_host(this->frame, this->backend);
    page->rebuild();
  } else if (page->get_backend() != this->backend) {
    page->set_backend(this->backend);
  }

  this->split->set_right_component(page);
  laf::update_ui_tree(*page);
  page->update_theme();
  this->active = page;
  this->active_index = index;

  rebuild_menu_bar();
  this->active->activate();
  if (focus_in_page) {
    auto new_page_owns_focus = false;
    for (auto component = KeyboardFocusManager::single->get_focus_owner(); component; component = component->get_parent()) {
      if (component == this->active) {
        new_page_owns_focus = true;
        break;
      }
    }
    if (not new_page_owns_focus) {
      this->tree->request_focus(FocusEvent::Cause::ACTIVATION);
    }
  }
  update_description();
  update_title();
}

void DemoApp::rebuild_menu_bar() {
  MenuSelectionManager::single->clear_selected_path();

  auto bar = make_component<MenuBar>();
  bar->set_name("menu bar");

  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  if (this->active and this->active->get_open_request()) {
    add_item(file_menu, "Open...", 'O', [this] {
      open_file();
    }, KeyStroke { KeyEvent::VK_O, InputEvent::CTRL_DOWN });
  }
  add_item(file_menu, "Exit", 'x', [] {
    terminal.shutdown();
  }, KeyStroke { KeyEvent::VK_Q, InputEvent::CTRL_DOWN });
  bar->add(file_menu);

  if (this->active) {
    for (auto &&menu : this->active->create_menus()) {
      bar->add(menu);
    }
  }

  auto laf_menu = laf::create_look_and_feel_menu(this->backend, [this](std::string next) {
    this->requested_backend = std::move(next);
    terminal.shutdown();
  });
  bar->add(laf_menu.menu);

  auto theme_group = std::make_shared<ButtonGroup>();
  auto theme_menu = make_component<Menu>("Theme");
  theme_menu->set_mnemonic('T');
  auto add_theme = [&](std::string name) {
    auto item = add_radio_item(theme_menu, theme_group, name.empty() ? "Built-in" : name, 0,
                               this->theme_name == name, [this, name] {
                                 this->requested_theme = name;
                                 terminal.shutdown();
                               });
    item->set_client_property(Messages::TRANSLATABLE_PROPERTY, false);
  };
  add_theme({ });
  for (auto &&name : list_themes(find_theme_dir(this->backend))) {
    add_theme(name);
  }
  bar->add(theme_menu);

  auto language_group = std::make_shared<ButtonGroup>();
  auto language_menu = make_component<Menu>("Language");
  language_menu->set_mnemonic('N');
  auto add_language = [&](std::string name, std::string locale) {
    auto item = add_radio_item(language_menu, language_group, name, 0, Messages::get_locale() == locale,
                               [locale] {
                                 Messages::set_locale(locale);
                               });
    item->set_client_property(Messages::TRANSLATABLE_PROPERTY, false);
  };
  add_language("English", "");
  add_language("Deutsch", "de");
  add_language("Français", "fr");
  add_language("Русский", "ru");
  add_language("中文", "zh");
  bar->add(language_menu);

  this->frame->set_menu_bar(bar);
  this->laf_choice = std::move(laf_menu);
  this->theme_group = std::move(theme_group);
  this->language_group = std::move(language_group);
}

void DemoApp::open_file() {
  auto page = active_page();
  if (not page) {
    return;
  }
  auto request = page->get_open_request();
  if (not request) {
    return;
  }

  auto options = FileChooser::Options { };
  if (not request->extensions.empty()) {
    options.filters.push_back(FileChooser::Filter { request->filter, request->extensions });
  }
  options.recent = { this->last_directory };
  options.favourites = { home_directory() };

  auto title = std::string(Messages::get(request->title));
  auto picked = FileChooser::show_dialog(this->frame, title, this->last_directory, options);
  if (not picked) {
    return;
  }

  auto error = std::error_code { };
  this->last_directory = std::filesystem::is_directory(*picked, error) ? *picked : picked->parent_path();
  page->open_file(*picked);
  update_description();
}

void DemoApp::prepare_backend_switch() {
  MenuSelectionManager::single->clear_selected_path();
  if (this->active) {
    this->active->deactivate();
  }
}

void DemoApp::set_backend(std::string backend) {
  this->backend = std::move(backend);
  apply_divider_size();
  apply_tree_face();
  if (this->active) {
    this->active->set_backend(this->backend);
    this->active->update_theme();
  }
  rebuild_menu_bar();
  if (this->active) {
    this->active->activate();
  }
  update_description();
  update_title();
}

void DemoApp::apply_theme(std::string name) {
  this->theme_name = std::move(name);
  apply_tree_face();
  apply_pane_borders();
  if (this->active) {
    this->active->update_theme();
  }
  rebuild_menu_bar();
}

void DemoApp::apply_pane_borders() {
  if (not this->split) {
    return;
  }
  auto pane_border = [this](std::string title) {
    auto line = std::dynamic_pointer_cast<LineBorder>(laf::LookAndFeel::get_border(this->split.get(), "SplitPane.Pane.Border"));
    if (not line) {
      auto color = laf::LookAndFeel::get<std::optional<Color>>(this->split.get(), "SplitPane.ForegroundColor");
      if (not color) {
        color = this->split->get_foreground_color();
      }
      line = std::make_shared<LineBorder>(Stroke::LIGHT, color);
    }
    auto alignment = parse_horizontal_alignment(laf::LookAndFeel::get<std::string>(this->split.get(), "SplitPane.Pane.TitleAlignment", "LEFT"));
    return std::make_shared<TitledBorder>(
        std::move(line),
        laf::LookAndFeel::get<std::optional<Color>>(this->split.get(), "SplitPane.Pane.FocusedColor"),
        std::move(title),
        laf::LookAndFeel::get<std::optional<Color>>(this->split.get(), "SplitPane.Pane.TitleForegroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(this->split.get(), "SplitPane.Pane.FocusedTitleForegroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(this->split.get(), "SplitPane.Pane.TitleBackgroundColor"),
        laf::LookAndFeel::get<std::optional<Color>>(this->split.get(), "SplitPane.Pane.FocusedTitleBackgroundColor"),
        alignment);
  };
  this->split->get_left_pane()->set_border(pane_border("Components"));
  this->split->get_right_pane()->set_border(pane_border(this->active ? this->active->get_title() : std::string { }));
  this->split->get_left_pane()->invalidate();
  this->split->get_right_pane()->invalidate();
  this->split->get_left_pane()->revalidate();
  this->split->get_right_pane()->revalidate();
  this->split->repaint();
}

void DemoApp::refresh_theme_overrides() {
  apply_tree_face();
  apply_pane_borders();
}

void DemoApp::apply_divider_size() {
  auto metrics = screen.get_text_metrics();
  if (not this->split or not metrics) {
    return;
  }
  // 24 tree cells, but never more than half the screen: on a sixel cell wider
  // than the terminal's text cell the fixed count would otherwise hand the
  // whole frame to the tree.
  auto location = std::min(24 * metrics->get_char_width('M'), screen.get_size().width / 2);
  this->split->set_divider_location(location);
}

void DemoApp::apply_tree_face() {
  // The tree's rows sit on Tree.BackgroundColor; the scroll pane's viewport
  // paints the cells below the last row, so it takes the same face instead of
  // the theme's generic viewport color.
  auto face = laf::LookAndFeel::get<std::optional<Color>>("Tree.BackgroundColor");
  if (this->tree_scroll) {
    this->tree_scroll->set_background_color(face);
    this->tree_scroll->get_viewport()->set_background_color(face);
  }
  if (this->tree_panel) {
    this->tree_panel->set_background_color(face);
  }
}

void DemoApp::update_title() {
  apply_pane_borders();
  if (this->active) {
    terminal.set_title("tui++ demo - " + this->active->get_title() + " (" + this->backend + ')');
  } else {
    terminal.set_title("tui++ demo (" + this->backend + ')');
  }
}

void DemoApp::update_description() {
  if (this->description) {
    this->description->set_lines(this->active ? this->active->description() : std::vector<std::string> { });
  }
}

std::optional<std::string> DemoApp::take_backend_request() {
  return std::exchange(this->requested_backend, std::nullopt);
}

std::optional<std::string> DemoApp::take_theme_request() {
  return std::exchange(this->requested_theme, std::nullopt);
}

}
