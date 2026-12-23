#pragma once

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/DialogUI.h>

#include <functional>
#include <memory>

namespace tui {
class FileChooser;
class KeyEvent;
class Tree;
}

namespace tui::laf {

// The FileChooser's delegate: the DialogUI interactions plus the chooser's
// wiring of the path field, filter combo, Up and path buttons, entries and
// places lists, the lazy ancestor tree's keys and popup dismissal, and the
// Alt+Up / Backspace parent shortcut. The chooser keeps the directory, the
// entries, the filters, the places, the models and the widgets.
class FileChooserUI: public DialogUI {
  class DismissObserver;

  FileChooser *chooser = nullptr;
  ActionListener filter_listener;
  MousePressedListener path_button_listener;
  ChangeListener path_field_listener;
  std::function<void(KeyEvent &)> key_listener;
  ActionListener list_listener;
  MouseMovedListener places_move_listener;
  ActionListener places_action_listener;
  MouseClickedListener path_tree_listener;
  std::shared_ptr<DismissObserver> dismiss_observer;
  std::weak_ptr<Tree> wired_path_tree;

public:
  virtual ~FileChooserUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Closes the path tree's popup interactions when the chooser hides it.
  void path_tree_closed();

private:
  void filter_changed(ActionEvent &e);
  void path_button_pressed(MousePressEvent &e);
  void path_field_changed(ChangeEvent &e);
  void key_pressed(KeyEvent &e);
  void list_action(ActionEvent &e);
  void places_mouse_moved(MouseMoveEvent &e);
  void places_action(ActionEvent &e);
  void path_tree_clicked(MouseClickEvent &e);
  void parent_action(ActionEvent &e);
  void dismiss_check(MousePressEvent &e);

  void wire_path_tree();
  void detach_path_tree();
  void install_dismiss_observer();
  void uninstall_dismiss_observer();
};

}
