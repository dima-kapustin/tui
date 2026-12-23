#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/ChangeEvent.h>

#include <memory>

namespace tui {
class KeyEvent;
class SearchField;
class Window;
}

namespace tui::laf {

// The look and interactions of a SearchField. The box has no face of its own:
// the field and the button carry the theme, and the box is their layout. The
// delegate owns:
//   - the field's ChangeEvent that toggles the clear button and fires the
//     box's ChangeEvent;
//   - the clear button's action that clears the text and returns the focus to
//     the field;
//   - the window key forwarder that clears the text on Escape while the field
//     holds the focus.
class SearchFieldUI: public ComponentUI {
  class KeyForwarder;

  SearchField *search = nullptr;
  ChangeListener field_listener;
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;

public:
  virtual ~SearchFieldUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the box becomes displayable, or
  // when the look-and-feel is installed while the box already has a window.
  void attach_to_window();
  void detach_from_window();

private:
  void key_pressed(KeyEvent &e);
  void text_changed(ChangeEvent &e);
};

}
