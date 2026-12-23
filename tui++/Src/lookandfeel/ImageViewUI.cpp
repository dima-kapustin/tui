#include <tui++/lookandfeel/ImageViewUI.h>

#include <tui++/Graphics.h>
#include <tui++/ImageView.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>

#include <algorithm>

namespace tui::laf {

// The framework dispatches keys to windows, not to the focus owner, so the
// view registers a forwarder on its owning window while it is displayable.
class ImageViewUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<ImageView> view;

public:
  explicit KeyForwarder(std::weak_ptr<ImageView> const &view) :
      view(view) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto view = this->view.lock();
    if (view and KeyboardFocusManager::single->get_focus_owner() == view) {
      if (auto ui = view->get_ui()) {
        ui->key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

ImageViewUI::~ImageViewUI() {
  detach_from_window();
}

void ImageViewUI::install_ui(std::shared_ptr<Component> const &c) {
  this->view = static_cast<ImageView *>(c.get());
  ComponentUI::install_ui(c);
  attach_to_window();
}

void ImageViewUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  detach_from_window();
  this->view = nullptr;
  ComponentUI::uninstall_ui(c);
}

void ImageViewUI::attach_to_window() {
  if (not this->view) {
    return;
  }
  auto window = this->view->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::static_pointer_cast<ImageView>(this->view->shared_from_this()));
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void ImageViewUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void ImageViewUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<ImageView const &>(*c);
  if (not view.image) {
    return;
  }
  auto const bounds = view.get_image_bounds();
  if (not bounds.empty()) {
    g.draw_image(*view.image, bounds);
  }
}

void ImageViewUI::key_pressed(KeyEvent &e) {
  if (not this->view) {
    return;
  }
  auto &view = *this->view;
  auto const step = std::max(1, std::min(view.get_width(), view.get_height()) / 8);
  switch (e.get_key_code()) {
  case KeyEvent::VK_LEFT:
    view.pan_by(-step, 0);
    break;
  case KeyEvent::VK_RIGHT:
    view.pan_by(step, 0);
    break;
  case KeyEvent::VK_UP:
    view.pan_by(0, -step);
    break;
  case KeyEvent::VK_DOWN:
    view.pan_by(0, step);
    break;
  case KeyEvent::VK_PLUS:
  case KeyEvent::VK_EQUALS:
    view.set_zoom(view.get_zoom() * 1.25);
    break;
  case KeyEvent::VK_MINUS:
    view.set_zoom(view.get_zoom() / 1.25);
    break;
  case KeyEvent::VK_0:
  case KeyEvent::VK_HOME:
    view.fit();
    break;
  default:
    return;
  }
  e.consume();
}

}
