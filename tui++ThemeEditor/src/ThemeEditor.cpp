#include "ThemeEditor.h"

#include "ThemeEditors.h"
#include "ThemePreviews.h"
#include "ThemeTreeModel.h"

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Table.h>
#include <tui++/TextMetrics.h>
#include <tui++/TreeTable.h>
#include <tui++/table/DefaultTableColumnModel.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/TableSelectionEvent.h>
#include <tui++/event/TreeExpansionEvent.h>

#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace editor {

using namespace tui;

namespace {

std::filesystem::path find_theme_dir(std::string const &backend) {
  auto dir = std::filesystem::current_path();
  for (;;) {
    auto candidate = dir / ".tui" / "laf" / backend;
    if (std::filesystem::is_directory(candidate)) {
      return candidate;
    }
    if (not dir.has_parent_path() or dir == dir.parent_path()) {
      break;
    }
    dir = dir.parent_path();
  }
  return { };
}

std::vector<std::string> list_themes(std::string const &backend) {
  auto names = std::vector<std::string> { };
  auto dir = find_theme_dir(backend);
  if (dir.empty()) {
    return names;
  }
  auto error = std::error_code { };
  for (auto const &entry : std::filesystem::directory_iterator(dir, error)) {
    if (entry.is_regular_file() and entry.path().extension() == ".tui") {
      names.push_back(entry.path().stem().string());
    }
  }
  std::sort(names.begin(), names.end());
  return names;
}

std::string theme_path(std::string const &name, std::string const &backend) {
  auto dir = find_theme_dir(backend);
  if (dir.empty() or name.empty()) {
    return { };
  }
  auto path = dir / (name + ".tui");
  return std::filesystem::is_regular_file(path) ? path.string() : std::string { };
}

void add_item(std::shared_ptr<Menu> const &menu, std::string text, std::function<void()> action) {
  auto item = make_component<MenuItem>(std::move(text));
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
}

// A press on a top-level menu closes its already-open popup immediately; the
// release must remember that press so the menu does not reopen it. A press on
// a closed menu closes the other top-level popups first.
void wire_menu_popup_toggle(std::shared_ptr<Menu> const &menu, std::initializer_list<std::shared_ptr<Menu>> others) {
  auto weak_self = std::weak_ptr<Menu> { menu };
  auto weak_others = std::vector<std::weak_ptr<Menu>> { };
  for (auto const &other : others) {
    weak_others.emplace_back(other);
  }
  auto open_at_press = std::make_shared<bool>(false);
  menu->add_listener([weak_self, weak_others, open_at_press](MousePressEvent &e) {
    auto self = weak_self.lock();
    if (not self) {
      return;
    }
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      *open_at_press = self->is_popup_menu_visible();
      if (*open_at_press) {
        self->set_popup_menu_visible(false);
        self->set_armed(true);
        self->repaint();
        e.consume();
      }
      return;
    }
    if (e.id != MousePressEvent::MOUSE_RELEASED) {
      return;
    }
    if (*open_at_press) {
      *open_at_press = false;
      e.consume();
      return;
    }
    if (not self->is_popup_menu_visible()) {
      for (auto const &weak_other : weak_others) {
        if (auto other = weak_other.lock()) {
          other->set_popup_menu_visible(false);
        }
      }
      self->set_popup_menu_visible(true);
    }
    self->set_armed(true);
    self->repaint();
    e.consume();
  });
}

}

class StatusLine: public Panel {
public:
  std::function<std::string()> text;

  StatusLine() = default;

  void paint(Graphics &g) override {
    Panel::paint(g);
    if (auto foreground = get_foreground_color()) {
      g.set_foreground_color(*foreground);
    }
    auto current = this->text ? this->text() : std::string { };
    auto metrics = screen.get_text_metrics();
    auto columns = get_width() / std::max(1, metrics->get_char_width('M'));
    if (int(current.size()) > columns) {
      current.resize(std::size_t(std::max(0, columns)));
    }
    g.draw_string(current, 0, 0);
  }
};

std::shared_ptr<ThemeEditor> ThemeEditor::build(std::string backend, std::shared_ptr<std::string> requested_backend, std::string theme_name) {
  auto app = std::shared_ptr<ThemeEditor>(new ThemeEditor(std::move(backend), std::move(requested_backend), std::move(theme_name)));
  app->build_ui();
  app->load_theme(app->theme_name);
  return app;
}

ThemeEditor::ThemeEditor(std::string backend, std::shared_ptr<std::string> requested_backend, std::string theme_name) :
    backend(std::move(backend)),
    theme_name(std::move(theme_name)),
    requested_backend(std::move(requested_backend)) {
  if (this->theme_name.empty()) {
    this->theme_name = "default";
  }
}

void ThemeEditor::build_ui() {
  this->frame = make_component<Frame>();
  this->frame->set_name("theme editor frame");
  this->frame->set_size(screen.get_size());

  this->previews = std::make_shared<PreviewRegistry>();

  this->table = make_component<TreeTable>();
  this->table->set_name("theme tree table");
  auto value_renderer = std::make_shared<ThemeValueCellRenderer>();
  auto value_editor = std::make_shared<ThemeValueCellEditor>();
  auto name_renderer = std::make_shared<ThemeNameCellRenderer>();
  auto preview_renderer = std::make_shared<ThemePreviewRenderer>(this->previews);
  // The preview column has the only weight: it takes the width the object and
  // value columns leave, and Table re-runs the fit whenever the layout gives
  // the table a new width.
  auto preview_column = TableColumn { "Preview", 12, preview_renderer };
  preview_column.weight = 1.0;
  auto columns = std::vector<TableColumn> { };
  columns.push_back(TableColumn { "Object", 30, name_renderer });
  columns.push_back(TableColumn { "Value", 24, value_renderer, TableColumn::UNASSIGNED_MODEL_COLUMN, value_editor });
  columns.push_back(std::move(preview_column));
  this->table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::move(columns)));
  this->table->set_tree_column(0);

  auto pane = make_component<ScrollPane>();
  pane->set_name("theme scroll pane");
  pane->set_viewport_view(this->table);
  this->frame->add(pane, BorderLayout::CENTER);

  this->status = std::make_shared<StatusLine>();
  this->status->set_name("theme status line");
  this->status->text = [weak = weak_from_this()] {
    auto app = weak.lock();
    return app ? app->status_text() : std::string { };
  };
  this->frame->add(this->status, BorderLayout::SOUTH);
  apply_metric_sizes();

  this->table->get_selection_model()->add_listener([weak = weak_from_this()](TableSelectionEvent &) {
    if (auto app = weak.lock()) {
      app->refresh_status();
    }
  });
  this->table->add_listener([weak = weak_from_this()](TreeExpansionEvent &) {
    if (auto app = weak.lock()) {
      app->refresh_status();
    }
  });

  build_menu();
  this->frame->set_visible(true);
}

void ThemeEditor::build_menu() {
  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');

  auto open_menu = make_component<Menu>("Open");
  open_menu->set_mnemonic('O');
  auto names = list_themes(this->backend);
  auto all_names = names;
  for (auto const &other : { "text", "sixel" }) {
    for (auto const &name : list_themes(other)) {
      if (std::find(all_names.begin(), all_names.end(), name) == all_names.end()) {
        all_names.push_back(name);
      }
    }
  }
  std::sort(all_names.begin(), all_names.end());
  if (all_names.empty()) {
    add_item(open_menu, "(no themes found)", [] { });
  } else {
    for (auto const &name : all_names) {
      auto weak = weak_from_this();
      add_item(open_menu, name, [weak, name] {
        if (auto app = weak.lock()) {
          app->load_theme(name);
        }
      });
    }
  }
  file_menu->add(open_menu);

  add_item(file_menu, "Save", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->save();
    }
  });
  add_item(file_menu, "Reload", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->reload();
    }
  });
  add_item(file_menu, "Exit", [] {
    terminal.shutdown();
  });

  auto edit_menu = make_component<Menu>("Edit");
  edit_menu->set_mnemonic('E');
  add_item(edit_menu, "Override Inherited", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->override_selected();
    }
  });
  add_item(edit_menu, "Revert to Inherited", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->revert_selected();
    }
  });

  auto view_menu = make_component<Menu>("View");
  view_menu->set_mnemonic('V');
  add_item(view_menu, "Expand All", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->expand_all(true);
    }
  });
  add_item(view_menu, "Collapse All", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->expand_all(false);
    }
  });
  auto show_inherited = make_component<CheckBoxMenuItem>("Show Inherited");
  auto weak_item = std::weak_ptr<CheckBoxMenuItem> { show_inherited };
  show_inherited->add_listener([weak = weak_from_this(), weak_item](ActionEvent &) {
    auto item = weak_item.lock();
    if (auto app = weak.lock(); app and item) {
      app->set_show_inherited(item->is_selected());
    }
  });
  view_menu->add(show_inherited);

  auto requested = this->requested_backend;
  auto laf_choice = laf::create_look_and_feel_menu(this->backend, [requested](std::string next) {
    *requested = std::move(next);
    terminal.shutdown();
  });
  this->laf_group = laf_choice.group;

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(edit_menu);
  menu_bar->add(view_menu);
  menu_bar->add(laf_choice.menu);
  this->frame->set_menu_bar(menu_bar);
  menu_bar->set_name("theme menu bar");
  wire_menu_popup_toggle(file_menu, { edit_menu, view_menu, laf_choice.menu });
  wire_menu_popup_toggle(edit_menu, { file_menu, view_menu, laf_choice.menu });
  wire_menu_popup_toggle(view_menu, { file_menu, edit_menu, laf_choice.menu });
  wire_menu_popup_toggle(laf_choice.menu, { file_menu, edit_menu, view_menu });
}

bool ThemeEditor::load_document(std::string name) {
  if (name.empty()) {
    return false;
  }
  auto error = std::error_code { };
  auto path = std::filesystem::is_regular_file(std::filesystem::path(name), error) ? name : theme_path(name, this->backend);
  if (path.empty()) {
    return false;
  }
  auto document = std::make_shared<ThemeDocument>();
  if (not document->load_file(path)) {
    return false;
  }
  this->document = std::move(document);
  this->theme_name = std::move(name);
  this->path = std::move(path);
  return true;
}

void ThemeEditor::load_theme(std::string name) {
  if (not load_document(name)) {
    this->message = "No theme file: " + name;
    refresh_status();
    return;
  }
  this->dirty = false;
  this->message = "Opened " + this->path;
  laf::LookAndFeel::get_current()->load_theme_text(this->document->text());
  this->previews->refresh();
  laf::update_ui_tree(*this->frame);
  install_model();
  apply_metric_sizes();
  this->table->request_focus(FocusEvent::Cause::ACTIVATION);
  this->frame->repaint();
  refresh_status();
}

void ThemeEditor::install_model() {
  auto expanded = std::unordered_set<std::string> { };
  auto had_model = bool(this->model);
  if (this->model) {
    auto snapshot = [&](std::shared_ptr<ThemeItemNode> const &node, auto &self) -> void {
      if (not node->is_root() and this->table->is_expanded(node)) {
        expanded.insert(node->is_global() ? std::string("Global") : node->path);
      }
      for (auto const &child : node->children) {
        self(child, self);
      }
    };
    snapshot(this->model->get_root_item(), snapshot);
  }

  this->model = std::make_shared<ThemeTreeModel>(this->document, this->show_inherited);
  this->table->set_tree_table_model(this->model);
  this->model->add_listener([weak = weak_from_this()](ChangeEvent &) {
    if (auto app = weak.lock()) {
      app->dirty = true;
      app->message = "Applied";
      app->apply_theme();
    }
  });

  auto root = this->model->get_root_item();
  this->table->set_expanded(root, true);
  auto restore = [&](std::shared_ptr<ThemeItemNode> const &node, auto &self) -> void {
    if (not node->is_root()) {
      auto key = node->is_global() ? std::string("Global") : node->path;
      if (expanded.contains(key)) {
        this->table->set_expanded(node, true);
      }
    }
    for (auto const &child : node->children) {
      self(child, self);
    }
  };
  restore(root, restore);
  if (not had_model) {
    for (auto const &child : root->children) {
      if (child->is_global()) {
        this->table->set_expanded(child, true);
      }
    }
  }
}

void ThemeEditor::set_show_inherited(bool value) {
  if (this->show_inherited == value) {
    return;
  }
  this->show_inherited = value;
  install_model();
  this->message = value ? "Inherited properties shown" : "Inherited properties hidden";
  refresh_status();
}

void ThemeEditor::apply_structural_change(std::string message) {
  this->dirty = true;
  this->message = std::move(message);
  laf::LookAndFeel::get_current()->load_theme_text(this->document->text());
  this->previews->refresh();
  laf::update_ui_tree(*this->frame);
  install_model();
  apply_metric_sizes();
  this->frame->repaint();
  refresh_status();
}

void ThemeEditor::override_selected() {
  auto selected = this->table ? this->table->get_selection_model()->get_selected_cell() : std::nullopt;
  auto item = selected ? std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(selected->row)) : nullptr;
  auto parent = item ? item->parent.lock() : nullptr;
  if (not item or not item->inherited or not item->source or not parent or not parent->source) {
    this->message = "Select an inherited property to override";
    refresh_status();
    return;
  }
  auto added = this->document->add_property(parent->source, item->name, item->source->get_value());
  if (not added) {
    this->message = "Could not override " + item->path;
    refresh_status();
    return;
  }
  apply_structural_change("Overrode " + item->path);
}

void ThemeEditor::revert_selected() {
  auto selected = this->table ? this->table->get_selection_model()->get_selected_cell() : std::nullopt;
  auto item = selected ? std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(selected->row)) : nullptr;
  if (not item or item->inherited or not item->source or not item->is_property()) {
    this->message = "Select an own property to revert";
    refresh_status();
    return;
  }
  auto path = item->path;
  if (not this->document->remove_property(item->source)) {
    this->message = "Could not revert " + path;
    refresh_status();
    return;
  }
  apply_structural_change("Reverted " + path);
}

void ThemeEditor::apply_theme() {
  if (not this->document) {
    return;
  }
  laf::LookAndFeel::get_current()->load_theme_text(this->document->text());
  this->previews->refresh();
  laf::update_ui_tree(*this->frame);
  apply_metric_sizes();
  this->frame->repaint();
  refresh_status();
}

void ThemeEditor::apply_metric_sizes() {
  auto metrics = screen.get_text_metrics();
  if (this->status and metrics) {
    this->status->set_preferred_size(Dimension { 0, metrics->get_line_height() });
  }
}

void ThemeEditor::refresh_status() {
  if (this->status) {
    this->status->repaint();
  }
}

std::string ThemeEditor::status_text() const {
  auto result = this->path.empty() ? std::string("built-in") : this->path;
  if (this->dirty) {
    result += " *";
  }
  result += "  [";
  result += this->backend;
  result += "]";

  if (this->table) {
    if (auto selected = this->table->get_selection_model()->get_selected_cell()) {
      if (auto node = std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(selected->row))) {
        if (not node->path.empty()) {
          result += "  ";
          result += node->path;
        }
        if (node->inherited and not node->inherited_from.empty()) {
          result += "  inherited from ";
          result += node->inherited_from;
        }
      }
    }
  }
  if (not this->message.empty()) {
    result += "  ";
    result += this->message;
  }
  return result;
}

void ThemeEditor::save() {
  if (not this->document or this->path.empty()) {
    this->message = "No file to save";
    refresh_status();
    return;
  }
  if (this->document->save(this->path)) {
    this->dirty = false;
    this->message = "Saved";
  } else {
    this->message = "Save failed";
  }
  refresh_status();
}

void ThemeEditor::reload() {
  auto name = this->theme_name;
  if (not load_document(name)) {
    this->message = "Reload failed";
    refresh_status();
    return;
  }
  this->dirty = false;
  this->message = "Reloaded";
  laf::LookAndFeel::get_current()->load_theme_text(this->document->text());
  this->previews->refresh();
  laf::update_ui_tree(*this->frame);
  install_model();
  apply_metric_sizes();
  this->frame->repaint();
  refresh_status();
}

void ThemeEditor::expand_all(bool expanded) {
  if (not this->table or not this->model) {
    return;
  }
  auto visit = [&](std::shared_ptr<ThemeItemNode> const &node, auto &self) -> void {
    if (not node->is_root()) {
      this->table->set_expanded(node, expanded);
    }
    for (auto const &child : node->children) {
      self(child, self);
    }
  };
  visit(this->model->get_root_item(), visit);
  refresh_status();
}

void ThemeEditor::set_backend(std::string backend) {
  this->backend = std::move(backend);
  if (not load_document(this->theme_name)) {
    if (not load_document("default")) {
      this->document = std::make_shared<ThemeDocument>();
      this->document->load_text({ });
      this->path.clear();
      this->theme_name.clear();
      this->message = "No theme file for this backend; built-in theme";
    }
  }
  this->dirty = false;
  laf::LookAndFeel::get_current()->load_theme_text(this->document->text());
  this->previews->refresh();
  install_model();
  apply_metric_sizes();
  refresh_status();
}

}
