#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/PasteEvent.h>

#include <functional>
#include <memory>

namespace tui {
class KeyEvent;
class TextField;
class Window;
}

namespace tui::laf {

// The look and feel of a TextField: the themed face, the text with its
// selection highlight, the placeholder hint and the caret, plus the
// interactions -- the mouse press, click and drag that place the caret and
// select, the focus and paste listeners, the editing, navigation, clipboard
// and undo key bindings, and the window key forwarder for typing and Enter.
// The field keeps its content, caret, selection and undo state.
class TextFieldUI: public ComponentUI {
  class KeyForwarder;
  class DragObserver;

  TextField *field = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&TextFieldUI::mouse_pressed, this, std::placeholders::_1);
  MouseClickedListener mouse_clicked_listener = std::bind(&TextFieldUI::mouse_clicked, this, std::placeholders::_1);
  std::function<void(FocusEvent &)> focus_listener = std::bind(&TextFieldUI::focus_changed, this, std::placeholders::_1);
  std::function<void(PasteEvent &)> paste_listener = std::bind(&TextFieldUI::pasted, this, std::placeholders::_1);
  bool mouse_dragging = false;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  std::shared_ptr<DragObserver> drag_observer;

public:
  virtual ~TextFieldUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the field becomes displayable, or
  // when the look-and-feel is installed while the field already has a window.
  void attach_to_window();
  void detach_from_window();

  // The key entry points the window's forwarder calls. A subclass that owns
  // the keys of its own gesture (a completion popup, a submit key) overrides
  // one and calls the base for the rest.
  virtual void key_pressed(KeyEvent &e);
  virtual void key_typed(KeyEvent &e);

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void install_key_bindings();
  void mouse_pressed(MousePressEvent &e);
  void mouse_clicked(MouseClickEvent &e);
  void focus_changed(FocusEvent &e);
  void pasted(PasteEvent &e);
  void on_mouse_drag(int x);
  void on_mouse_release();
  void register_drag_observer();
  void unregister_drag_observer();
};

}
