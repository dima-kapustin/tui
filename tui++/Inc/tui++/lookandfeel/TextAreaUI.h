#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/PasteEvent.h>

#include <functional>
#include <memory>

namespace tui {
class KeyEvent;
class TextArea;
class Window;
}

namespace tui::laf {

// The look and feel of a TextArea: the face, the visible rows with the
// selection, search-match and occurrence highlights, the caret and the message
// row, plus the interactions -- the mouse press, click and drag selection, the
// focus and paste listeners and the window key forwarder with the editing,
// navigation and search keys. The area keeps the buffer, the caret, the
// selection, the search and the commands.
class TextAreaUI: public ComponentUI {
  class KeyForwarder;
  class DragObserver;

  TextArea *area = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&TextAreaUI::mouse_pressed, this, std::placeholders::_1);
  MouseClickedListener mouse_clicked_listener = std::bind(&TextAreaUI::mouse_clicked, this, std::placeholders::_1);
  std::function<void(FocusEvent &)> focus_listener = std::bind(&TextAreaUI::focus_changed, this, std::placeholders::_1);
  std::function<void(PasteEvent &)> paste_listener = std::bind(&TextAreaUI::pasted, this, std::placeholders::_1);
  bool mouse_dragging = false;
  bool mouse_drag_block = false;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  std::shared_ptr<DragObserver> drag_observer;

public:
  virtual ~TextAreaUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the area becomes displayable, or
  // when the look-and-feel is installed while the area already has a window.
  void attach_to_window();
  void detach_from_window();

  // Stops a drag selection in progress (the buffer was replaced).
  void cancel_drag();

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void mouse_pressed(MousePressEvent &e);
  void mouse_clicked(MouseClickEvent &e);
  void focus_changed(FocusEvent &e);
  void pasted(PasteEvent &e);
  void mouse_drag(int x, int y);
  void mouse_release();
  void register_drag_observer();
  void unregister_drag_observer();
  void key_pressed(KeyEvent &e);
  void key_typed(KeyEvent &e);
};

}
