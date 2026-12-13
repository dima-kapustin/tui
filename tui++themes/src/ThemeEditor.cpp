#include "ThemeEditor.h"

#include "ThemeEditors.h"
#include "ThemePreviews.h"
#include "ThemeTreeModel.h"
#include "ThemeUtil.h"

#include <tui++/AbstractButton.h>
#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/Component.h>
#include <tui++/Dialog.h>
#include <tui++/Graphics.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/PopupMenu.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Table.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/TreeTable.h>
#include <tui++/Viewport.h>
#include <tui++/table/DefaultTableColumnModel.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/TableSelectionEvent.h>
#include <tui++/event/TreeExpansionEvent.h>

#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <optional>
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

// A modal single-line prompt. Returns the entered text, or nothing on Cancel,
// Escape or an empty entry.
std::optional<std::string> prompt_text(std::shared_ptr<Frame> const &owner, std::string const &title, std::string const &initial) {
  auto dialog = make_component<Dialog>(owner, title, Dialog::ModalityType::APPLICATION_MODAL);
  auto content = make_component<Panel>();
  content->set_layout(std::make_shared<BoxLayout>(content.get(), BoxLayout::Y));
  auto field = make_component<TextField>(initial, 48);
  field->select_all();
  content->add(field);
  auto buttons = make_component<Panel>();
  buttons->set_layout(std::make_shared<BoxLayout>(buttons.get(), BoxLayout::X));
  auto ok = make_component<Button>("OK");
  auto cancel = make_component<Button>("Cancel");
  buttons->add(ok);
  buttons->add(cancel);
  content->add(buttons);
  dialog->add(content);
  dialog->get_root_pane()->set_default_dutton(ok);

  auto result = std::make_shared<std::optional<std::string>>();
  auto weak_dialog = std::weak_ptr<Dialog> { dialog };
  auto weak_field = std::weak_ptr<TextField> { field };
  ok->add_listener([result, weak_field, weak_dialog](ActionEvent &) {
    if (auto field = weak_field.lock(); field and not field->get_text().empty()) {
      *result = field->get_text();
    }
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });
  cancel->add_listener([weak_dialog](ActionEvent &) {
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });
  dialog->add_listener([weak_dialog](KeyEvent &e) {
    if (e.id == KeyEvent::KEY_PRESSED and e.get_key_code() == KeyEvent::VK_ESCAPE) {
      if (auto dialog = weak_dialog.lock()) {
        dialog->set_visible(false);
      }
      e.consume();
    }
  });

  dialog->pack();
  dialog->set_location_relative_to(owner);
  dialog->set_visible(true);
  return *result;
}

// A modal yes/no prompt: `accept_text` closes it with true, Cancel, Escape
// and closing the window with false.
bool confirm(std::shared_ptr<Frame> const &owner, std::string const &title, std::string const &accept_text) {
  auto dialog = make_component<Dialog>(owner, title, Dialog::ModalityType::APPLICATION_MODAL);
  auto buttons = make_component<Panel>();
  buttons->set_layout(std::make_shared<BoxLayout>(buttons.get(), BoxLayout::X));
  auto accept = make_component<Button>(accept_text);
  auto cancel = make_component<Button>("Cancel");
  buttons->add(accept);
  buttons->add(cancel);
  dialog->add(buttons);
  dialog->get_root_pane()->set_default_dutton(cancel);

  auto result = std::make_shared<bool>(false);
  auto weak_dialog = std::weak_ptr<Dialog> { dialog };
  accept->add_listener([result, weak_dialog](ActionEvent &) {
    *result = true;
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });
  cancel->add_listener([weak_dialog](ActionEvent &) {
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });
  dialog->add_listener([weak_dialog](KeyEvent &e) {
    if (e.id == KeyEvent::KEY_PRESSED and e.get_key_code() == KeyEvent::VK_ESCAPE) {
      if (auto dialog = weak_dialog.lock()) {
        dialog->set_visible(false);
      }
      e.consume();
    }
  });

  dialog->pack();
  dialog->set_location_relative_to(owner);
  dialog->set_visible(true);
  return *result;
}

// The fields a new value block starts with. A border's color follows the
// component that owns it, or is black for a global declaration.
void add_value_defaults(ThemeDocument &document, std::shared_ptr<ThemeDocument::Node> const &block, std::string const &name, std::string const &border_color) {
  if (name == "Border") {
    document.add_property(block, "Stroke", "LIGHT");
    document.add_property(block, "Color", border_color);
  } else if (name == "Shadow") {
    document.add_property(block, "Color", "#000000");
    document.add_property(block, "Opacity", "0.5");
    if (auto offset = document.add_block(block, "Offset")) {
      document.add_property(offset, "X", "2");
      document.add_property(offset, "Y", "1");
    }
    document.add_property(block, "Spread", "0");
  } else {
    for (auto field : { "Top", "Left", "Bottom", "Right" }) {
      document.add_property(block, field, "0");
    }
  }
}

// The component of a detached sample that accepts the pointer at `point`
// (sample coordinates), with `point` converted to its coordinates. The
// window dispatcher's hit test is reused, so a hidden child -- a combo's
// editor while the combo is not editable -- never takes the press. The
// sample's layout is current: the preview paint sizes and validates it
// before any pointer can reach the cell.
std::shared_ptr<Component> pointer_target(std::shared_ptr<Component> const &sample, Point &point) {
  auto target = sample->get_mouse_event_target(Rectangle { point.x, point.y, 1, 1 });
  if (target and target != sample) {
    auto screen = convert_point_to_screen(point.x, point.y, sample);
    point = convert_point_from_screen(screen, target);
  }
  return target;
}

} // namespace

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
    this->theme_name = "light";
  }
}

void ThemeEditor::build_ui() {
  this->frame = make_component<Frame>();
  this->frame->add_listener([](WindowEvent &e) {
    if (e.id == WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  this->frame->set_name("theme editor frame");
  this->frame->set_size(screen.get_size());

  this->previews = std::make_shared<PreviewRegistry>();

  this->table = make_component<TreeTable>();
  this->table->set_name("theme tree table");
  auto value_renderer = std::make_shared<ThemeValueCellRenderer>();
  auto value_editor = std::make_shared<ThemeValueCellEditor>();
  this->row_hover = std::make_shared<ThemeRowHover>();
  auto name_renderer = std::make_shared<ThemeNameCellRenderer>(this->row_hover);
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
  this->table->set_header_visible(false);

  auto pane = make_component<ScrollPane>();
  pane->set_name("theme scroll pane");
  pane->set_viewport_view(this->table);
  this->scroll = pane;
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
  this->table->add_listener([weak = weak_from_this()](MouseMoveEvent &e) {
    if (auto app = weak.lock()) {
      app->update_row_hover(e.x, e.y);
      app->forward_preview_mouse(e);
    }
  });
  this->table->add_listener([weak = weak_from_this()](MousePressEvent &e) {
    if (auto app = weak.lock()) {
      app->update_row_hover(e.x, e.y);
      app->forward_preview_mouse(e);
    }
  });
  this->table->add_listener([weak = weak_from_this()](MouseClickEvent &e) {
    if (auto app = weak.lock(); app and not app->handle_row_action(e.x, e.y)) {
      app->forward_preview_mouse(e);
    }
  });
  this->table->add_listener([weak = weak_from_this()](MouseOverEvent &e) {
    if (auto app = weak.lock()) {
      if (e.id == MouseOverEvent::MOUSE_EXITED) {
        app->clear_preview_hover();
        app->set_row_hover(-1);
      } else {
        app->update_row_hover(e.x, e.y);
      }
    }
  });

  // The table's context menu is rebuilt for the row under each popup trigger;
  // the Edit menu stays as the keyboard fallback.
  this->context_menu = make_component<PopupMenu>();
  this->table->set_component_popup_menu(this->context_menu);
  this->table->add_listener([weak = weak_from_this()](MousePressEvent &e) {
    if (auto app = weak.lock(); app and e.id == MousePressEvent::MOUSE_PRESSED and e.is_popup_trigger) {
      app->rebuild_context_menu(e.x, e.y);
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
  add_item(file_menu, "Save As...", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->save_as();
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
  add_item(edit_menu, "Clear Value", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->clear_selected();
    }
  });
  add_item(edit_menu, "Add Property...", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->add_selected_property();
    }
  });
  add_item(edit_menu, "Add Border", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->add_block_to_selected("Border");
    }
  });
  add_item(edit_menu, "Remove Border", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->remove_block_from_selected("Border");
    }
  });
  add_item(edit_menu, "Add Shadow", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->add_block_to_selected("Shadow");
    }
  });
  add_item(edit_menu, "Remove Shadow", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->remove_block_from_selected("Shadow");
    }
  });
  add_item(edit_menu, "Add Insets", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->add_block_to_selected("Margin");
    }
  });
  add_item(edit_menu, "Remove Insets", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->remove_block_from_selected("Margin");
    }
  });
  edit_menu->add_separator();
  add_item(edit_menu, "Add Border Declaration...", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->add_declaration("Border");
    }
  });
  add_item(edit_menu, "Add Shadow Declaration...", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->add_declaration("Shadow");
    }
  });
  add_item(edit_menu, "Remove Declaration", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->remove_declaration();
    }
  });
  add_item(edit_menu, "Rename...", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->rename_declaration();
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
  auto laf_choice = laf::create_look_and_feel_menu(this->backend, [weak = weak_from_this(), requested](std::string next) {
    auto app = weak.lock();
    if (not app or not app->confirm_discard()) {
      // The radio already moved; put it back on the backend still in use.
      if (app and app->laf_group) {
        for (auto const &button : app->laf_group->get_buttons()) {
          if (not button) {
            continue;
          }
          auto text = button->get_text();
          auto same = text.size() == app->backend.size() and
              std::ranges::equal(text, app->backend, [](char left, char right) {
                return std::tolower(static_cast<unsigned char>(left)) == right;
              });
          if (same) {
            app->laf_group->set_selected(button->get_model(), true);
            break;
          }
        }
      }
      return;
    }
    *requested = std::move(next);
    terminal.shutdown();
  }, "Theme", Char { 'T' });
  this->laf_group = laf_choice.group;
  laf_choice.menu->add_separator();
  add_item(laf_choice.menu, "Apply Edited Theme", [weak = weak_from_this()] {
    if (auto app = weak.lock()) {
      app->apply_edited_theme();
      app->message = "Applied edited theme";
      app->refresh_status();
    }
  });

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(edit_menu);
  menu_bar->add(view_menu);
  menu_bar->add(laf_choice.menu);
  this->frame->set_menu_bar(menu_bar);
  menu_bar->set_name("theme menu bar");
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
  this->removed_properties.clear();
  return true;
}

void ThemeEditor::load_theme(std::string name) {
  if (not confirm_discard()) {
    return;
  }
  if (not load_document(name)) {
    this->message = "No theme file: " + name;
    refresh_status();
    return;
  }
  this->dirty = false;
  this->message = "Opened " + this->path;
  apply_edited_theme();
  refresh_previews();
  install_model();
  this->table->request_focus(FocusEvent::Cause::ACTIVATION);
  this->frame->repaint();
  refresh_status();
}

void ThemeEditor::install_model() {
  if (this->row_hover) {
    this->row_hover->row = -1;
    this->row_hover->buttons.clear();
  }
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

  this->model = std::make_shared<ThemeTreeModel>(this->document, this->show_inherited, this->removed_properties);
  // The root is a view holder: its children are the top-level rows.
  this->table->set_root_visible(false);
  this->table->set_tree_table_model(this->model);
  this->model->add_listener([weak = weak_from_this()](ChangeEvent &) {
    if (auto app = weak.lock()) {
      app->dirty = true;
      app->message = "Edited";
      app->refresh_previews();
    }
  });

  auto root = this->model->get_root_item();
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

  // One sample per preview-owning subtree: the component block (or Global)
  // merges its visible descendant rows into one preview cell.
  //   - The sample is painted once, centered in the whole area.
  //   - A nested block stays inside its ancestor's sample.
  auto preview_column = this->table->get_model_column(2);
  auto declare_span = [&](std::shared_ptr<ThemeItemNode> const &node, auto &self) -> void {
    if (not node->preview_target().empty()) {
      this->table->set_subtree_span(node, preview_column, HorizontalAlignment::LEFT, VerticalAlignment::CENTER);
      return;
    }
    for (auto const &child : node->children) {
      self(child, self);
    }
  };
  declare_span(root, declare_span);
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
  auto selected_path = std::string { };
  auto selected_column = size_t { 0 };
  if (auto selected = this->table ? this->table->get_selection_model()->get_selected_cell() : std::nullopt) {
    if (auto node = std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(selected->row))) {
      selected_path = node->is_global() ? std::string("Global") : node->path;
      selected_column = selected->column;
    }
  }

  this->dirty = true;
  this->message = std::move(message);
  // Rebuilding the model resets the view; a property edit must leave the
  // tree where the user was looking.
  auto viewport = this->scroll ? this->scroll->get_viewport() : std::shared_ptr<Viewport> { };
  auto view_position = viewport ? viewport->get_view_position() : Point { };
  refresh_previews();
  install_model();

  if (not selected_path.empty()) {
    auto find = [&](std::shared_ptr<ThemeItemNode> const &node, auto &self) -> std::shared_ptr<ThemeItemNode> {
      auto key = node->is_global() ? std::string("Global") : node->path;
      if (key == selected_path) {
        return node;
      }
      for (auto const &child : node->children) {
        if (auto found = self(child, self)) {
          return found;
        }
      }
      return { };
    };
    if (auto node = find(this->model->get_root_item(), find)) {
      auto row = this->table->get_row_for_node(node);
      if (row >= 0) {
        this->table->select_cell(size_t(row), selected_column);
      }
    }
  }
  if (viewport) {
    viewport->set_view_position(view_position);
  }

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
  auto parent = item->parent.lock();
  auto position = size_t { 0 };
  if (parent) {
    auto found = std::find(parent->children.begin(), parent->children.end(), item);
    position = size_t(std::distance(parent->children.begin(), found));
  }
  auto removed = RemovedProperty {
      parent and not parent->is_global() ? parent->path : std::string { },
      item->name,
      item->raw_value(),
      position };
  if (not this->document->remove_property(item->source)) {
    this->message = "Could not revert " + path;
    refresh_status();
    return;
  }
  // Keep the row, struck out, so '+' can restore the same line.
  this->removed_properties[path] = std::move(removed);
  apply_structural_change("Reverted " + path);
}

void ThemeEditor::clear_selected() {
  auto selected = this->table ? this->table->get_selection_model()->get_selected_cell() : std::nullopt;
  auto item = selected ? std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(selected->row)) : nullptr;
  if (not item or item->inherited or not item->source or not item->is_property()) {
    this->message = "Select an own property to clear";
    refresh_status();
    return;
  }
  auto path = item->path;
  this->table->value_changed(selected->row, 1, CellValue("none"));
  this->message = "Cleared " + path;
  refresh_status();
}

void ThemeEditor::add_selected_property() {
  auto selected = this->table ? this->table->get_selection_model()->get_selected_cell() : std::nullopt;
  auto item = selected ? std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(selected->row)) : nullptr;

  // '+' on a reverted row puts the same property back without a prompt.
  if (item and item->is_removed()) {
    auto parent = item->parent.lock();
    auto block = parent ? (parent->is_global() ? this->document->get_root() : parent->source) : nullptr;
    if (not block) {
      this->message = "Select a block to add a property";
      refresh_status();
      return;
    }
    auto value = item->removed_value.empty() ? std::string("none") : item->removed_value;
    auto added = this->document->add_property(block, item->name, value);
    if (not added) {
      this->message = "Could not restore " + item->path;
      refresh_status();
      return;
    }
    this->removed_properties.erase(item->path);
    apply_structural_change("Restored " + item->path);
    return;
  }

  auto block = std::shared_ptr<ThemeDocument::Node> { };
  if (item) {
    if (item->is_global()) {
      block = this->document->get_root();
    } else if (item->source) {
      block = item->source->is_block() ? item->source : std::dynamic_pointer_cast<ThemeDocument::Node>(item->source->get_parent());
    }
  }
  if (not block) {
    this->message = "Select a block to add a property";
    refresh_status();
    return;
  }

  auto initial = item and item->is_property() and not item->inherited
      ? item->name + ": " + item->raw_value()
      : std::string { };
  auto text = prompt_text(this->frame, "Add Property", initial);
  if (not text) {
    return;
  }

  auto trim = [](std::string_view value) {
    while (not value.empty() and std::isspace(static_cast<unsigned char>(value.front()))) {
      value.remove_prefix(1);
    }
    while (not value.empty() and std::isspace(static_cast<unsigned char>(value.back()))) {
      value.remove_suffix(1);
    }
    return std::string(value);
  };
  auto colon = text->find(':');
  auto name = trim(std::string_view(*text).substr(0, colon));
  auto value = colon == std::string::npos ? std::string { } : trim(std::string_view(*text).substr(colon + 1));
  if (value.empty()) {
    value = "none";
  }

  auto added = this->document->add_property(block, name, value);
  if (not added) {
    this->message = "Could not add " + name;
    refresh_status();
    return;
  }
  this->removed_properties.erase(added->get_path());
  apply_structural_change("Added " + added->get_path());
}

std::shared_ptr<ThemeItemNode> ThemeEditor::selected_item() const {
  auto selected = this->table ? this->table->get_selection_model()->get_selected_cell() : std::nullopt;
  return selected ? std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(selected->row)) : nullptr;
}

std::shared_ptr<ThemeItemNode> ThemeEditor::selected_component() const {
  auto node = selected_item();
  while (node and not node->is_component_block()) {
    node = node->parent.lock();
  }
  return node;
}

void ThemeEditor::add_block_to_selected(std::string name) {
  auto component = selected_component();
  if (not component or not component->source) {
    this->message = "Select a component block";
    refresh_status();
    return;
  }
  auto path = component->path + "." + name;
  auto existing = this->document->find(path);
  if (not existing and name == "Margin") {
    existing = this->document->find(component->path + ".Insets");
  }
  if (existing and not (existing->is_property() and existing->get_value() == "none")) {
    this->message = name + " already present";
    refresh_status();
    return;
  }
  auto block = this->document->add_block(component->source, name, name == "Border" ? "LineBorder" : "");
  if (not block) {
    this->message = "Could not add " + name;
    refresh_status();
    return;
  }
  auto color = name == "Border"
      ? color_hex(laf::LookAndFeel::get<Color>(component->path + ".ForegroundColor", Color { 0, 0, 0 }))
      : std::string { };
  add_value_defaults(*this->document, block, name, color);
  apply_structural_change("Added " + name + " to " + component->name);
}

void ThemeEditor::remove_block_from_selected(std::string name) {
  auto component = selected_component();
  if (not component or not component->source) {
    this->message = "Select a component block";
    refresh_status();
    return;
  }
  auto block = this->document->find(component->path + "." + name);
  if (not block and name == "Margin") {
    block = this->document->find(component->path + ".Insets");
  }
  if (block and block->is_property() and block->get_value() == "none") {
    this->message = name + " is already none";
    refresh_status();
    return;
  }
  if (block and block->is_block()) {
    if (not this->document->set_block_none(block)) {
      this->message = "Could not remove " + name;
      refresh_status();
      return;
    }
  } else if (block and block->is_property()) {
    this->document->set_value(block, "none");
  } else if (not this->document->add_property(component->source, name, "none")) {
    // A component that names no Border/Margin of its own still needs the
    // explicit `none` to clear a built-in object.
    this->message = "Could not remove " + name;
    refresh_status();
    return;
  }
  apply_structural_change("Removed " + name + " from " + component->name);
}

void ThemeEditor::add_declaration(std::string kind) {
  auto text = prompt_text(this->frame, "Add " + kind + " Declaration", "");
  if (not text) {
    return;
  }
  auto name = trim_text(*text);
  // A class name, a value type or an existing block is not a free name; the
  // parser reads the first two as a type, not as a declaration.
  if (not is_identifier(name) or is_reserved_declaration_name(name)) {
    this->message = "Not a free declaration name: " + name;
    refresh_status();
    return;
  }
  if (this->document->find(name)) {
    this->message = name + " already exists";
    refresh_status();
    return;
  }

  // Declarations are read before the components that use them: insert above
  // the first component, after the global defaults and declarations.
  auto root = this->document->get_root();
  auto index = root->get_child_count();
  for (auto i = size_t { 0 }; i != root->get_child_count(); ++i) {
    auto child = std::dynamic_pointer_cast<ThemeDocument::Node>(root->get_child(i));
    if (not child) {
      continue;
    }
    auto global = child->is_property() or child->get_name() == "Font" or child->get_name() == "Shadow" or child->is_declaration();
    if (not global) {
      index = i;
      break;
    }
  }

  auto block = this->document->insert_block(root, index, name, kind == "Border" ? "LineBorder" : "Shadow");
  if (not block) {
    this->message = "Could not add " + kind + " declaration " + name;
    refresh_status();
    return;
  }
  add_value_defaults(*this->document, block, kind, "#000000");
  apply_structural_change("Added " + kind + " declaration " + name);
}

std::vector<std::string> ThemeEditor::declaration_references(std::string const &name) const {
  auto result = std::vector<std::string> { };
  if (not this->document) {
    return result;
  }
  auto visit = [&](ThemeDocument::NodePtr const &node, auto &self) -> void {
    // The same bare-name references rename_declaration rewrites: a header that
    // inherits the declaration and any property whose whole value is its name.
    if (node->is_block() and node->get_base() == name) {
      result.push_back(node->get_path());
    } else if (node->is_property() and node->get_value() == name) {
      result.push_back(node->get_path());
    }
    for (auto i = size_t { 0 }; i != node->get_child_count(); ++i) {
      if (auto child = std::dynamic_pointer_cast<ThemeDocument::Node>(node->get_child(i))) {
        self(child, self);
      }
    }
  };
  visit(this->document->get_root(), visit);
  return result;
}

void ThemeEditor::remove_declaration() {
  auto item = selected_item();
  if (not item or not item->declaration or not item->source) {
    this->message = "Select a declaration";
    refresh_status();
    return;
  }
  auto name = item->name;
  auto type = item->declaration_type();
  auto noun = type.empty() ? std::string("value") : type;
  auto references = declaration_references(name);
  if (not references.empty()) {
    auto prompt = "Remove " + noun + " " + name + "? " + std::to_string(references.size()) +
        (references.size() == 1 ? " reference still names it." : " references still name it.");
    if (not confirm(this->frame, prompt, "Remove")) {
      return;
    }
  }
  auto removed = item->source->is_block()
      ? this->document->remove_block(item->source)
      : this->document->remove_property(item->source);
  if (not removed) {
    this->message = "Could not remove " + name;
    refresh_status();
    return;
  }
  apply_structural_change("Removed " + noun + " declaration " + name);
}

void ThemeEditor::rename_declaration() {
  auto item = selected_item();
  if (not item or not item->is_renamable_global()) {
    this->message = "Select a global declaration";
    refresh_status();
    return;
  }
  auto row = this->table->get_row_for_node(item);
  if (row < 0) {
    return;
  }
  // The tree edits the name in place; committing it renames the document
  // declaration and every reference (see ThemeTreeModel::value_changed).
  this->table->select_cell(size_t(row), 0);
  this->table->start_editing(size_t(row), 0);
}

void ThemeEditor::rebuild_context_menu(int x, int y) {
  if (not this->context_menu or not this->table) {
    return;
  }
  while (this->context_menu->get_component_count() != 0) {
    this->context_menu->remove(size_t { 0 });
  }
  auto add = [this](std::string text, std::function<void()> action) {
    auto item = this->context_menu->add(std::move(text));
    item->add_listener([action = std::move(action)](ActionEvent &) {
      action();
    });
  };

  auto row = this->table->get_row_at(y);
  if (row >= 0) {
    this->table->select_cell(size_t(row), size_t(std::max(0, this->table->get_column_at(x))));
  }
  auto item = row >= 0 ? std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(size_t(row))) : nullptr;
  auto weak = weak_from_this();
  add("Add Border Declaration...", [weak] {
    if (auto app = weak.lock()) {
      app->add_declaration("Border");
    }
  });
  add("Add Shadow Declaration...", [weak] {
    if (auto app = weak.lock()) {
      app->add_declaration("Shadow");
    }
  });
  if (not item or item->is_root()) {
    return;
  }

  // The Global group's descendants are value defaults and declarations, not
  // components: only the declaration actions apply to them.
  auto global = false;
  for (auto node = item; node; node = node->parent.lock()) {
    global = global or node->is_global();
  }
  if (global) {
    if (item->is_renamable_global()) {
      this->context_menu->add_separator();
      add("Rename...", [weak] {
        if (auto app = weak.lock()) {
          app->rename_declaration();
        }
      });
      if (item->declaration) {
        add("Remove Declaration", [weak] {
          if (auto app = weak.lock()) {
            app->remove_declaration();
          }
        });
      }
    }
    return;
  }
  this->context_menu->add_separator();

  add("Add Border", [weak] {
    if (auto app = weak.lock()) {
      app->add_block_to_selected("Border");
    }
  });
  add("Remove Border", [weak] {
    if (auto app = weak.lock()) {
      app->remove_block_from_selected("Border");
    }
  });
  add("Add Shadow", [weak] {
    if (auto app = weak.lock()) {
      app->add_block_to_selected("Shadow");
    }
  });
  add("Remove Shadow", [weak] {
    if (auto app = weak.lock()) {
      app->remove_block_from_selected("Shadow");
    }
  });
  add("Add Insets", [weak] {
    if (auto app = weak.lock()) {
      app->add_block_to_selected("Margin");
    }
  });
  add("Remove Insets", [weak] {
    if (auto app = weak.lock()) {
      app->remove_block_from_selected("Margin");
    }
  });
  add("Add Property...", [weak] {
    if (auto app = weak.lock()) {
      app->add_selected_property();
    }
  });

  if (item->is_property()) {
    this->context_menu->add_separator();
    if (item->inherited) {
      add("Override Inherited", [weak] {
        if (auto app = weak.lock()) {
          app->override_selected();
        }
      });
    } else {
      add("Revert to Inherited", [weak] {
        if (auto app = weak.lock()) {
          app->revert_selected();
        }
      });
      add("Clear Value", [weak] {
        if (auto app = weak.lock()) {
          app->clear_selected();
        }
      });
    }
  }
}

void ThemeEditor::update_row_hover(int x, int y) {
  set_row_hover(this->table ? this->table->get_row_at(y) : -1);
}

void ThemeEditor::set_row_hover(int row) {
  if (not this->row_hover or row == this->row_hover->row) {
    return;
  }
  auto repaint_row = [this](int target) {
    if (not this->table or target < 0) {
      return;
    }
    auto bounds = this->table->get_cell_bounds(size_t(target), this->table->get_tree_column());
    if (not bounds.empty()) {
      this->table->repaint(bounds);
    }
  };
  auto old = std::exchange(this->row_hover->row, row);
  repaint_row(old);
  this->row_hover->buttons.clear();
  if (row >= 0) {
    auto item = std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(size_t(row)));
    this->row_hover->buttons = row_actions(item.get());
  }
  repaint_row(row);
}

bool ThemeEditor::handle_row_action(int x, int y) {
  if (not this->table) {
    return false;
  }
  auto row = this->table->get_row_at(y);
  auto column = this->table->get_column_at(x);
  if (row < 0 or column != int(this->table->get_tree_column())) {
    return false;
  }
  auto item = std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(size_t(row)));
  auto buttons = row_actions(item.get());
  if (buttons.empty()) {
    return false;
  }
  auto bounds = this->table->get_cell_bounds(size_t(row), size_t(column));
  auto unit = std::max(1, this->table->get_cell_width());
  auto start = row_action_start(bounds.width, unit, buttons.size());
  auto relative = x - bounds.x - start;
  if (start < 0 or relative < 0) {
    return false;
  }
  auto slot = size_t(relative / (2 * unit));
  if (slot >= buttons.size() or relative % (2 * unit) >= unit) {
    return false;
  }
  this->table->select_cell(size_t(row), size_t(column));
  perform_row_action(buttons[slot].action);
  return true;
}

void ThemeEditor::perform_row_action(RowAction action) {
  switch (action) {
  case RowAction::ADD_PROPERTY:
    add_selected_property();
    break;
  case RowAction::RENAME:
    rename_declaration();
    break;
  case RowAction::REMOVE_DECLARATION:
    remove_declaration();
    break;
  case RowAction::REVERT_PROPERTY:
    revert_selected();
    break;
  case RowAction::REMOVE_BORDER:
    remove_block_from_selected("Border");
    break;
  case RowAction::REMOVE_SHADOW:
    remove_block_from_selected("Shadow");
    break;
  case RowAction::REMOVE_INSETS:
    remove_block_from_selected("Margin");
    break;
  }
}

void ThemeEditor::forward_preview_mouse(MouseEvent &e) {
  laf::LookAndFeel::ThemeScope scope(this->previews ? this->previews->get_theme() : nullptr);
  auto target = std::shared_ptr<Component> { };
  auto local = Point { };
  auto cell = Rectangle { };
  if (this->table and this->previews) {
    auto column = this->table->get_column_at(e.x);
    auto row = this->table->get_row_at(e.y);
    if (column == 2 and row >= 0) {
      // A merged preview cell resolves to the component block its rows
      // belong to.
      if (auto anchor = this->table->get_span_anchor(size_t(row), size_t(column))) {
        row = int(anchor->row);
      }
      auto node = std::dynamic_pointer_cast<ThemeItemNode>(this->table->get_node_at_row(size_t(row)));
      auto preview = node ? node->preview_target() : std::string { };
      if (not preview.empty()) {
        cell = this->table->get_cell_bounds(size_t(row), size_t(column));
        auto span = this->table->get_cell_span(size_t(row), size_t(column));
        auto area = this->previews->place(preview, cell, span.horizontal, span.vertical);
        local = Point { e.x - area.x, e.y - area.y };
        if (local.x >= 0 and local.x < area.width and local.y >= 0 and local.y < area.height) {
          if (auto sample = this->previews->get(preview)) {
            cell = area;
            sample->set_size(area.width, area.height);
            sample->validate();
            // The sample is painted, not parented: tell it where, so its own
            // hit test and the popups it opens use the painted face.
            sample->set_display_origin(convert_point_to_screen(area.x, area.y, this->table));
            target = pointer_target(sample, local);
          } else {
            cell = { };
          }
        } else {
          cell = { };
        }
      }
    }
  }

  if (not target) {
    clear_preview_hover();
    return;
  }

  if (this->preview_hover.lock() != target) {
    clear_preview_hover();
    this->preview_hover = target;
    auto entered = MouseOverEvent { target, MouseOverEvent::MOUSE_ENTERED, e.modifiers, local.x, local.y, e.when };
    target->dispatch_event(entered);
  }

  if (e.id == MouseMoveEvent::MOUSE_MOVED) {
    auto moved = MouseMoveEvent { target, e.modifiers, local.x, local.y, e.when };
    target->dispatch_event(moved);
  } else if (auto press = dynamic_cast<MousePressEvent *>(&e)) {
    auto forwarded = MousePressEvent { target, press->type(), press->button, press->modifiers, local.x, local.y, false, press->when };
    target->dispatch_event(forwarded);
  } else if (auto click = dynamic_cast<MouseClickEvent *>(&e)) {
    auto forwarded = MouseClickEvent { target, click->button, click->modifiers, local.x, local.y, click->click_count, false, click->when };
    target->dispatch_event(forwarded);
  }

  // The sample is detached: its own repaint reaches no window, so the cell the
  // event changed is damaged here.
  this->preview_hover_cell = cell;
  this->table->repaint(cell);
}

void ThemeEditor::clear_preview_hover() {
  auto target = this->preview_hover.lock();
  auto cell = std::exchange(this->preview_hover_cell, Rectangle { });
  if (not target) {
    return;
  }
  this->preview_hover.reset();
  auto exited = MouseOverEvent { target, MouseOverEvent::MOUSE_EXITED, InputEvent::NO_MODIFIERS, 0, 0 };
  target->dispatch_event(exited);
  if (this->table and not cell.empty()) {
    this->table->repaint(cell);
  }
}

bool ThemeEditor::confirm_discard() {
  return not this->dirty or confirm(this->frame, "Discard unsaved changes?", "Discard");
}

void ThemeEditor::apply_edited_theme() {
  if (not this->document) {
    return;
  }
  laf::LookAndFeel::get_current()->load_theme_text(this->document->text());
  laf::update_ui_tree(*this->frame);
  apply_metric_sizes();
  this->frame->repaint();
}

void ThemeEditor::refresh_previews() {
  if (not this->document or not this->previews) {
    return;
  }
  this->previews->refresh(laf::LookAndFeel::get_current()->make_theme_text(this->document->text()));
  if (this->table) {
    // The samples' preferred heights are inputs to the table's row layout, so
    // re-measure the table after the samples were refreshed, not before.
    laf::update_ui_tree(*this->table);
    this->table->revalidate();
  }
  if (this->frame) {
    this->frame->repaint();
  }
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

void ThemeEditor::save_as() {
  if (not this->document) {
    return;
  }
  auto target = prompt_text(this->frame, "Save As", this->path);
  if (not target) {
    return;
  }
  if (not this->document->save(*target)) {
    this->message = "Save failed: " + *target;
    refresh_status();
    return;
  }
  this->path = *target;
  this->theme_name = *target;
  this->dirty = false;
  this->message = "Saved";
  refresh_status();
}

void ThemeEditor::reload() {
  if (not confirm_discard()) {
    return;
  }
  auto name = this->theme_name;
  if (not load_document(name)) {
    this->message = "Reload failed";
    refresh_status();
    return;
  }
  this->dirty = false;
  this->message = "Reloaded";
  apply_edited_theme();
  refresh_previews();
  install_model();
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
    if (not load_document("light")) {
      this->document = std::make_shared<ThemeDocument>();
      this->document->load_text({ });
      this->path.clear();
      this->theme_name.clear();
      this->message = "No theme file for this backend; built-in theme";
    }
  }
  this->dirty = false;
  apply_edited_theme();
  refresh_previews();
  install_model();
  refresh_status();
}

}
