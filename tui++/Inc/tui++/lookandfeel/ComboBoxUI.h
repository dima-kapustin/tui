#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/Event.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/PopupMenuEvent.h>

#include <functional>
#include <memory>
#include <string>

namespace tui {
class ComboBox;
class KeyEvent;
class Window;
}

namespace tui::laf {

// The look and feel of a ComboBox: the field's face and selected item text,
// its theme colors, and the interactions -- the mouse press and focus change
// that toggle the dropdown, the drop-down arrow's press, the editor's live
// lookup and the popup list's hover and pick, the dropdown-dismiss observer,
// and the window key forwarder that runs the popup, lookup and commit keys.
// An editable combo's editor owns the keyboard focus and handles its own
// editing keys. The combo keeps the model, editor, selection, lookup and open
// state.
class ComboBoxUI: public ComponentUI {
  class KeyForwarder;
  class DismissObserver;

  ComboBox *combo = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&ComboBoxUI::mouse_pressed, this, std::placeholders::_1);
  MousePressedListener drop_down_listener = std::bind(&ComboBoxUI::drop_down_pressed, this, std::placeholders::_1);
  std::function<void(FocusEvent &)> focus_listener = std::bind(&ComboBoxUI::focus_changed, this, std::placeholders::_1);
  std::function<void(FocusEvent &)> editor_focus_listener = std::bind(&ComboBoxUI::editor_focus_changed, this, std::placeholders::_1);
  ChangeListener editor_listener = std::bind(&ComboBoxUI::editor_changed, this, std::placeholders::_1);
  MouseMovedListener list_move_listener = std::bind(&ComboBoxUI::list_mouse_moved, this, std::placeholders::_1);
  ActionListener list_action_listener = std::bind(&ComboBoxUI::list_action, this, std::placeholders::_1);
  std::function<void(PopupMenuEvent &)> popup_listener = std::bind(&ComboBoxUI::popup_became_invisible, this, std::placeholders::_1);
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  std::shared_ptr<DismissObserver> dismiss_observer;
  std::string lookup_buffer;
  EventClock::time_point lookup_buffer_time;

public:
  virtual ~ComboBoxUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;
  virtual bool is_focus_traversable(std::shared_ptr<const Component> const &c) const override;

  // Attaches the window key forwarder when the combo becomes displayable, or
  // when the look-and-feel is installed while the combo already has a window.
  void attach_to_window();
  void detach_from_window();

  // Watches screen presses while the dropdown is open, so a press outside the
  // combo and its dropdown dismisses it.
  void install_dismiss_observer();
  void uninstall_dismiss_observer();

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void mouse_pressed(MousePressEvent &e);
  void drop_down_pressed(MousePressEvent &e);
  void request_focus_for_input();
  void focus_changed(FocusEvent &e);
  void editor_focus_changed(FocusEvent &e);
  void editor_changed(ChangeEvent &e);
  void list_mouse_moved(MouseMoveEvent &e);
  void list_action(ActionEvent &e);
  void popup_became_invisible(PopupMenuEvent &e);
  void key_pressed(KeyEvent &e);
  void key_typed(KeyEvent &e);
  bool key_events_belong_to_self() const;
  void dismiss_check(MousePressEvent &e);
  std::shared_ptr<Window> popup_window() const;
  void move_popup_selection(int direction);
  void page_popup_selection(int direction);
  void jump_popup_selection(bool to_end);
};

}
