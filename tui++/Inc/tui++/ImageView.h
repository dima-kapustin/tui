#pragma once

#include <tui++/Component.h>
#include <tui++/Image.h>

#include <memory>

namespace tui {

class KeyEvent;
class ImageViewKeyForwarder;

// Shows one decoded image scaled to fit its bounds and centered. The arrow
// keys pan, `+`/`-` zoom and `0` returns to the fit. The image is drawn through
// Graphics::draw_image, so the text backend renders it as block art and the
// pixel backend at pixel resolution.
class ImageView: public Component {
  using base = Component;

public:
  ImageView();

  void set_image(std::shared_ptr<Image const> image);

  // How the image is placed in the view: FIT enlarges a small image to the
  // view, SCALE_DOWN keeps it at its own size and centers it.
  void set_image_scale(ImageScale scale);
  ImageScale get_image_scale() const {
    return this->image_scale;
  }

  std::shared_ptr<Image const> const &get_image() const {
    return this->image;
  }

  // 1.0 fits the image to the view; larger values zoom in.
  void set_zoom(double zoom);
  double get_zoom() const {
    return this->zoom;
  }

  void fit();
  void pan_by(int dx, int dy);

  virtual void paint(Graphics &g) override;

protected:
  void add_notify() override;
  void remove_notify() override;

  // The image rectangle in this view's units, centered and shifted by the pan
  // offset; empty without an image or without space.
  Rectangle get_image_bounds() const;

  // Handles the navigation keys; a subclass adds its own keys and leaves the
  // rest to this.
  virtual void on_key_pressed(KeyEvent &e);

  std::shared_ptr<Image const> image;
  ImageScale image_scale = ImageScale::FIT;
  double zoom = 1.0;
  Point pan_offset { };

private:
  std::shared_ptr<ImageViewKeyForwarder> key_forwarder;

  friend class ImageViewKeyForwarder;
};

}
