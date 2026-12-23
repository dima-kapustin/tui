#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui {
class ImageView;
class KeyEvent;
class Window;
}

namespace tui::laf {

// The look and interactions of an ImageView: it paints the image in its fitted
// rectangle and forwards the navigation keys -- the arrows pan, +/- zoom and
// 0/Home fits -- while the view holds the focus. The view keeps the image, the
// scale, the zoom and the pan offset.
class ImageViewUI: public ComponentUI {
  class KeyForwarder;

  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;

public:
  virtual ~ImageViewUI() override;

  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the view becomes displayable, or
  // when the look-and-feel is installed while the view already has a window.
  void attach_to_window();
  void detach_from_window();

protected:
  ImageView *view = nullptr;

  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

  // The navigation keys; a subclass adds its own keys and leaves the rest to
  // this.
  virtual void key_pressed(KeyEvent &e);
};

}
