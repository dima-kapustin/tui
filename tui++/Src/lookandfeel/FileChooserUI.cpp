#include <tui++/lookandfeel/FileChooserUI.h>

#include <tui++/ActionMap.h>
#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/DropDownButton.h>
#include <tui++/FileChooser.h>
#include <tui++/IconButton.h>
#include <tui++/InputMap.h>
#include <tui++/KeyStroke.h>
#include <tui++/List.h>
#include <tui++/Messages.h>
#include <tui++/PathField.h>
#include <tui++/Popup.h>
#include <tui++/Screen.h>
#include <tui++/Tree.h>
#include <tui++/Window.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <system_error>

namespace tui::laf {

// Watches mouse presses while the path tree's popup is open: a press outside
// the popup and its arrow dismisses it.
class FileChooserUI::DismissObserver final: public EventListener<Event>, public std::enable_shared_from_this<DismissObserver> {
  std::weak_ptr<FileChooser> chooser;

public:
  explicit DismissObserver(std::weak_ptr<FileChooser> const &chooser) :
      chooser(chooser) {
  }

  void event_dispatched(Event &e) override {
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    auto chooser = this->chooser.lock();
    if (not chooser) {
      screen.remove_listener(shared_from_this());
      return;
    }
    if (auto ui = chooser->get_ui()) {
      ui->dismiss_check(static_cast<MousePressEvent&>(e));
    }
  }
};

FileChooserUI::~FileChooserUI() {
  uninstall_dismiss_observer();
  detach_path_tree();
}

void FileChooserUI::install_ui(std::shared_ptr<Component> const &c) {
  this->chooser = static_cast<FileChooser *>(c.get());
  DialogUI::install_ui(c);

  auto weak_component = std::weak_ptr<Component> { c };
  this->filter_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::filter_changed);
  this->path_button_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::path_button_pressed);
  this->path_field_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::path_field_changed);
  this->key_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::key_pressed);
  this->list_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::list_action);
  this->places_move_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::places_mouse_moved);
  this->places_action_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::places_action);
  this->path_tree_listener = forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::path_tree_clicked);

  this->chooser->filter_combo->add_listener(this->filter_listener);
  this->chooser->path_button->add_listener(MousePressEvent::MOUSE_PRESSED, this->path_button_listener);
  this->chooser->path_field->add_listener(this->path_field_listener);
  this->chooser->add_listener(this->key_listener);
  this->chooser->list->add_listener(this->list_listener);
  this->chooser->places_list->add_listener(this->places_move_listener);
  this->chooser->places_list->add_listener(this->places_action_listener);

  auto weak_chooser = std::weak_ptr<FileChooser> { std::static_pointer_cast<FileChooser>(this->chooser->shared_from_this()) };
  this->chooser->path_field->set_submit_handler([weak_chooser](std::filesystem::path const &path) {
    if (auto chooser = weak_chooser.lock()) {
      auto error = std::error_code { };
      if (std::filesystem::is_directory(path, error)) {
        chooser->set_directory(path);
      } else {
        chooser->path_field->set_path(path);
      }
    }
  });
  this->chooser->up_button->set_action([weak_chooser] {
    if (auto chooser = weak_chooser.lock()) {
      chooser->open_parent();
    }
  });

  auto action_map = std::make_shared<ActionMap>();
  action_map->emplace("parent", forward_to_ui<FileChooserUI>(weak_component, &FileChooserUI::parent_action));
  auto input_map = std::make_shared<InputMap>();
  input_map->emplace(KeyStroke { KeyEvent::VK_UP, InputEvent::ALT_DOWN }, "parent");
  input_map->emplace(KeyStroke { KeyEvent::VK_BACK_SPACE, InputEvent::NO_MODIFIERS }, "parent");
  LookAndFeel::replace_action_map(this->chooser, action_map);
  LookAndFeel::replace_input_map(this->chooser, Component::WHEN_IN_FOCUSED_WINDOW, input_map);

  if (this->chooser->path_tree) {
    wire_path_tree();
  }
  if (this->chooser->is_path_tree_visible()) {
    install_dismiss_observer();
  }
}

void FileChooserUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  uninstall_dismiss_observer();
  detach_path_tree();
  if (this->chooser) {
    this->chooser->places_list->remove_listener(this->places_action_listener);
    this->chooser->places_list->remove_listener(this->places_move_listener);
    this->chooser->list->remove_listener(this->list_listener);
    this->chooser->remove_listener(this->key_listener);
    this->chooser->path_field->remove_listener(this->path_field_listener);
    this->chooser->path_button->remove_listener(MousePressEvent::MOUSE_PRESSED, this->path_button_listener);
    this->chooser->filter_combo->remove_listener(this->filter_listener);
    this->chooser->path_field->set_submit_handler({ });
    this->chooser->up_button->set_action({ });
    LookAndFeel::replace_action_map(this->chooser, nullptr);
    LookAndFeel::replace_input_map(this->chooser, Component::WHEN_IN_FOCUSED_WINDOW, nullptr);
  }
  this->chooser = nullptr;
  DialogUI::uninstall_ui(c);
}

void FileChooserUI::path_tree_closed() {
  uninstall_dismiss_observer();
}

void FileChooserUI::filter_changed(ActionEvent &) {
  if (this->chooser) {
    if (auto index = this->chooser->filter_combo->get_selected_index()) {
      this->chooser->set_filter(*index);
    }
  }
}

void FileChooserUI::path_button_pressed(MousePressEvent &e) {
  if (not this->chooser or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  if (this->chooser->is_path_tree_visible()) {
    this->chooser->hide_path_tree();
  } else {
    this->chooser->show_path_tree();
    wire_path_tree();
    if (this->chooser->is_path_tree_visible()) {
      install_dismiss_observer();
    }
  }
  e.consume();
}

void FileChooserUI::path_field_changed(ChangeEvent &) {
  if (this->chooser) {
    this->chooser->hide_path_tree();
  }
}

void FileChooserUI::key_pressed(KeyEvent &e) {
  if (not this->chooser or e.id != KeyEvent::KEY_PRESSED or not this->chooser->is_path_tree_visible()) {
    return;
  }
  auto selected = this->chooser->path_tree->get_selection_model()->get_selected_node();
  auto row = this->chooser->path_tree->get_row_for_node(selected);
  switch (e.get_key_code()) {
  case KeyEvent::VK_ESCAPE:
    this->chooser->hide_path_tree();
    e.consume();
    return;
  case KeyEvent::VK_UP:
    if (row > 0) {
      this->chooser->path_tree->select_row(std::size_t(row - 1));
    }
    e.consume();
    return;
  case KeyEvent::VK_DOWN:
    if (row >= 0 and row + 1 < int(this->chooser->path_tree->get_row_count())) {
      this->chooser->path_tree->select_row(std::size_t(row + 1));
    }
    e.consume();
    return;
  case KeyEvent::VK_ENTER:
    this->chooser->activate_path_tree();
    e.consume();
    return;
  default:
    return;
  }
}

void FileChooserUI::list_action(ActionEvent &) {
  if (this->chooser) {
    this->chooser->open_selected();
  }
}

void FileChooserUI::places_mouse_moved(MouseMoveEvent &e) {
  if (not this->chooser) {
    return;
  }
  // A row is not a component, so the list's tooltip follows the pointer. The
  // list is registered from set_places, which keeps the hover delay running
  // while the text changes under the pointer.
  auto tool_tip = std::string(Messages::get("Places"));
  if (auto index = this->chooser->places_list->get_index_at(e.y); index and *index < this->chooser->places.size()) {
    tool_tip = this->chooser->places[*index].string();
  }
  if (this->chooser->places_list->get_tool_tip_text() != tool_tip) {
    this->chooser->places_list->set_tool_tip_text(tool_tip);
  }
}

void FileChooserUI::places_action(ActionEvent &) {
  if (this->chooser) {
    if (auto index = this->chooser->places_list->get_selected_index()) {
      this->chooser->open_place(*index);
    }
  }
}

void FileChooserUI::path_tree_clicked(MouseClickEvent &e) {
  if (this->chooser and e.button == MouseEvent::LEFT_BUTTON) {
    this->chooser->activate_path_tree();
  }
}

void FileChooserUI::parent_action(ActionEvent &) {
  if (this->chooser) {
    this->chooser->open_parent();
  }
}

void FileChooserUI::dismiss_check(MousePressEvent &e) {
  if (not this->chooser) {
    return;
  }
  auto source = std::dynamic_pointer_cast<Component>(e.source);
  if (not source) {
    return;
  }
  for (auto c = source; c; c = c->get_parent()) {
    if (c.get() == this->chooser->path_button.get()) {
      return;
    }
  }
  if (this->chooser->path_popup and source->get_containing_window() == this->chooser->path_popup->get_window()) {
    return;
  }
  this->chooser->hide_path_tree();
}

void FileChooserUI::wire_path_tree() {
  auto tree = this->chooser ? this->chooser->path_tree : nullptr;
  if (this->wired_path_tree.lock() == tree) {
    return;
  }
  detach_path_tree();
  if (tree) {
    tree->add_listener(this->path_tree_listener);
    this->wired_path_tree = tree;
  }
}

void FileChooserUI::detach_path_tree() {
  if (auto tree = this->wired_path_tree.lock()) {
    tree->remove_listener(this->path_tree_listener);
  }
  this->wired_path_tree.reset();
}

void FileChooserUI::install_dismiss_observer() {
  if (not this->dismiss_observer and this->chooser) {
    this->dismiss_observer = std::make_shared<DismissObserver>(std::weak_ptr<FileChooser> { std::static_pointer_cast<FileChooser>(this->chooser->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_PRESS, this->dismiss_observer);
  }
}

void FileChooserUI::uninstall_dismiss_observer() {
  if (this->dismiss_observer) {
    screen.remove_listener(this->dismiss_observer);
    this->dismiss_observer.reset();
  }
}

}
