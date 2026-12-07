#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui {
class ScrollBar;
}

namespace tui::laf {

// The look of a ScrollBar: the track, the arrow cells at each end and the
// proportional thumb. The bar keeps its model, hit-testing and drag behavior;
// this delegate paints and owns the theme colors.
class ScrollBarUI: public ComponentUI {
  ScrollBar *scroll_bar = nullptr;

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
