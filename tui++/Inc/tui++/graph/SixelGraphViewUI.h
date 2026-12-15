#pragma once

#include <tui++/graph/GraphViewUI.h>

namespace tui::laf {

// Sixel look of a GraphView: the same grid-unit scene is mapped through the
// screen's cell metrics, so boxes, routes and arrowheads are crisp pixels
// while labels use the pixel font.
class SixelGraphViewUI: public GraphViewUI {
protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
