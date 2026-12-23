#pragma once

// ScrollBar - a one-cell scroll bar for a terminal cell backend.
//
// A one-cell-thick track between two arrow buttons. The thumb is proportional
// to the model's extent; pressing an arrow scrolls by the unit increment,
// clicking the track pages by the block increment, and the thumb can be
// dragged. All geometry is in the screen's units: terminal cells on the text
// screen, pixels on the graphic screen, with one terminal cell as the arrow
// box.

#include <tui++/BoundedRangeModel.h>
#include <tui++/Component.h>
#include <tui++/Orientation.h>

#include <memory>

namespace tui {

namespace laf {
class ScrollBarUI;
}

class ScrollBar: public Component {
  using base = Component;

public:
  // Orientation and how far one unit/block step scrolls. The model holds the
  // value in [minimum, maximum - extent].
  ScrollBar(Orientation orientation);

  friend class laf::ScrollBarUI;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  std::shared_ptr<laf::ScrollBarUI> get_ui() const;

  std::shared_ptr<BoundedRangeModel> get_model() const {
    return this->model;
  }

  Orientation get_orientation() const {
    return this->orientation;
  }

  int get_unit_increment() const {
    return this->unit_increment;
  }

  void set_unit_increment(int increment) {
    this->unit_increment = std::max(1, increment);
  }

  int get_block_increment() const {
    return this->block_increment;
  }

  void set_block_increment(int increment) {
    this->block_increment = std::max(1, increment);
  }

  // Geometry of the thumb in local coordinates (screen units), or an empty
  // rect when the bar is too small / the content fits.
  Rectangle get_thumb_rect() const;

  void set_value(int value) {
    this->model->set_value(value);
  }

  int get_value() const {
    return this->model->get_value();
  }

protected:
  // Called by make_component once the bar is owned by a shared pointer: the
  // window is told to forward drags to the look-and-feel's observer.
  void init() override;

  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  // The track and thumb geometry in screen units: the track between the arrow
  // cells, the thumb length (at least one cell) and its origin inside the
  // track, and the scrollable range.
  struct BarGeometry {
    int span;
    int thumb_len;
    int thumb_origin;
    int range;
  };
  BarGeometry get_bar_geometry() const;

  // The screen's cell box in its own units (1x1 on the text screen, the glyph
  // box in pixels on the graphic screen): one arrow at each end and a thumb
  // of at least one cell.
  int cell_width() const;
  int cell_height() const;

  std::shared_ptr<DefaultBoundedRangeModel> model = std::make_shared<DefaultBoundedRangeModel>();
  Orientation orientation;
  int unit_increment = 1;
  int block_increment = 10;
};

}
