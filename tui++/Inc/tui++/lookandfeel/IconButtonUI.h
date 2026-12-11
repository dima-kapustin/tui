#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

namespace tui::laf {

// The look of an IconButton: the face size it requests and the face/press
// inversion, which covers the glyph cells and leaves the trailing gap alone.
class IconButtonUI: public ComponentUI {
public:
  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
