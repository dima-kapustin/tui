#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>

#include <functional>

namespace tui {
class IconButton;
}

namespace tui::laf {

// The look and feel of an IconButton: the face size it requests, the
// face/press inversion that covers the glyph cells and leaves the trailing
// gap alone, and its interactions -- the mouse press, release and click that
// drive the gesture handler and the action, the focus repaint and the
// Enter/Space activation.
class IconButtonUI: public ComponentUI {
  IconButton *button = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&IconButtonUI::mouse_pressed, this, std::placeholders::_1);
  MouseClickedListener mouse_clicked_listener = std::bind(&IconButtonUI::mouse_clicked, this, std::placeholders::_1);
  std::function<void(FocusEvent &)> focus_listener = std::bind(&IconButtonUI::focus_changed, this, std::placeholders::_1);

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void mouse_pressed(MousePressEvent &e);
  void mouse_clicked(MouseClickEvent &e);
  void focus_changed(FocusEvent &e);
};

}
