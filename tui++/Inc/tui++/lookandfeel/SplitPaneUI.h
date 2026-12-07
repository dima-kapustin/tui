#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

namespace tui::laf {

// Paints a SplitPane: the face behind the children, the divider line and, when
// the feature is on, its one-touch arrows. The divider's stroke, color and
// thickness come from the theme's "SplitPane.Divider" border.
class SplitPaneUI: public ComponentUI {
public:
  void install_ui(std::shared_ptr<Component> const &c) override;

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
