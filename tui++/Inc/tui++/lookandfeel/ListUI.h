#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/MouseEvent.h>

#include <functional>
#include <memory>
#include <optional>

namespace tui {
class KeyEvent;
class List;
class Window;
}

namespace tui::laf {

// The look and feel of a List: the face, the selection band, the visible rows
// handed to the cell renderer, the theme colors, and the interactions -- the
// mouse press/release that selects a row and fires the pick action, and the
// keyboard navigation, selection and action keys. The list keeps its model,
// the selection model and the scrollable geometry.
class ListUI: public ComponentUI {
  class KeyForwarder;

  List *list = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&ListUI::mouse_pressed, this, std::placeholders::_1);
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;
  // The row under the press and the press's modifiers: the release over the
  // same row fires the ActionEvent with them.
  std::optional<size_t> pressed_index;
  InputEvent::Modifiers pressed_modifiers = InputEvent::NO_MODIFIERS;

public:
  virtual ~ListUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the list becomes displayable, or
  // when the look-and-feel is installed while the list already has a window.
  void attach_to_window();
  void detach_from_window();

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void mouse_pressed(MousePressEvent &e);
  void on_key_pressed(KeyEvent &e);
};

}
