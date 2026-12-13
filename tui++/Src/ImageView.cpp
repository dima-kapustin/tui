#include <tui++/ImageView.h>

#include <tui++/Graphics.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/Window.h>

#include <tui++/event/KeyEvent.h>

#include <algorithm>
#include <cmath>

namespace tui {

// The framework dispatches keys to windows, not to the focus owner, so the
// view registers a forwarder on its owning window while it is displayable.
class ImageViewKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<ImageView> view;

public:
  explicit ImageViewKeyForwarder(std::weak_ptr<ImageView> const &view) :
      view(view) {
  }

  void key_pressed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto view = this->view.lock(); view and KeyboardFocusManager::single->get_focus_owner() == view) {
        view->on_key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

ImageView::ImageView() {
  set_focusable(true);
}

void ImageView::set_image(std::shared_ptr<Image const> image) {
  // Repaint only the area the old and the new image occupy: the margins
  // around a scaled-down image keep their face, and a pixel backend then
  // re-encodes just the picture instead of the whole view.
  auto const old_bounds = get_image_bounds();
  this->image = std::move(image);
  auto const new_bounds = get_image_bounds();
  auto const damaged = old_bounds.empty() ? new_bounds
                       : new_bounds.empty() ? old_bounds
                                            : old_bounds | new_bounds;
  if (damaged.empty()) {
    repaint();
  } else {
    repaint(damaged.x, damaged.y, damaged.width, damaged.height);
  }
}

void ImageView::set_image_scale(ImageScale scale) {
  this->image_scale = scale;
  repaint();
}

void ImageView::set_zoom(double zoom) {
  this->zoom = std::clamp(zoom, 0.05, 64.0);
  repaint();
}

void ImageView::fit() {
  this->zoom = 1.0;
  this->pan_offset = { };
  repaint();
}

void ImageView::pan_by(int dx, int dy) {
  this->pan_offset.x += dx;
  this->pan_offset.y += dy;
  repaint();
}

Rectangle ImageView::get_image_bounds() const {
  auto const area = Rectangle { 0, 0, get_width(), get_height() };
  if (not this->image or area.empty()) {
    return { };
  }
  auto const fitted = fit_image(*this->image, area, this->image_scale, screen.get_unit_aspect_ratio());
  auto const width = std::max(1, int(std::lround(fitted.width * this->zoom)));
  auto const height = std::max(1, int(std::lround(fitted.height * this->zoom)));
  return { (area.width - width) / 2 + this->pan_offset.x, (area.height - height) / 2 + this->pan_offset.y, width, height };
}

void ImageView::paint(Graphics &g) {
  base::paint(g);
  if (not this->image) {
    return;
  }
  auto const bounds = get_image_bounds();
  if (not bounds.empty()) {
    g.draw_image(*this->image, bounds);
  }
}

void ImageView::on_key_pressed(KeyEvent &e) {
  auto const step = std::max(1, std::min(get_width(), get_height()) / 8);
  switch (e.get_key_code()) {
  case KeyEvent::VK_LEFT:
    pan_by(-step, 0);
    break;
  case KeyEvent::VK_RIGHT:
    pan_by(step, 0);
    break;
  case KeyEvent::VK_UP:
    pan_by(0, -step);
    break;
  case KeyEvent::VK_DOWN:
    pan_by(0, step);
    break;
  case KeyEvent::VK_PLUS:
  case KeyEvent::VK_EQUALS:
    set_zoom(this->zoom * 1.25);
    break;
  case KeyEvent::VK_MINUS:
    set_zoom(this->zoom / 1.25);
    break;
  case KeyEvent::VK_0:
  case KeyEvent::VK_HOME:
    fit();
    break;
  default:
    return;
  }
  e.consume();
}

void ImageView::add_notify() {
  if (auto window = get_containing_window()) {
    this->key_forwarder = std::make_shared<ImageViewKeyForwarder>(std::static_pointer_cast<ImageView>(shared_from_this()));
    window->add_listener(this->key_forwarder);
  }
  base::add_notify();
}

void ImageView::remove_notify() {
  if (auto window = get_containing_window(); window and this->key_forwarder) {
    window->remove_listener(this->key_forwarder);
  }
  this->key_forwarder.reset();
  base::remove_notify();
}

}
