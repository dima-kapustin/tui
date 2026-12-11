#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

namespace tui::laf {

// The look of a BusyIndicator: the current frame and the label, measured for
// the one-row preferred size and painted in the indicator's foreground.
class BusyIndicatorUI: public ComponentUI {
public:
  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
