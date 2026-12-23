#include <tui++/ImageView.h>

#include <tui++/Screen.h>

#include <tui++/lookandfeel/ImageViewUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>

namespace tui {

ImageView::ImageView() {
  set_focusable(true);
}

std::shared_ptr<laf::ImageViewUI> ImageView::get_ui() const {
  return std::static_pointer_cast<laf::ImageViewUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> ImageView::create_ui() {
  return laf::LookAndFeel::create_ui(this);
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

void ImageView::add_notify() {
  if (auto ui = get_ui()) {
    ui->attach_to_window();
  }
  base::add_notify();
}

void ImageView::remove_notify() {
  if (auto ui = get_ui()) {
    ui->detach_from_window();
  }
  base::remove_notify();
}

}
