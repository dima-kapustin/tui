#pragma once

#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

// The look of a tooltip: the theme's "ToolTip" face, border and margin, and
// the tip's text in one line per '\n'. The text is measured line by line, so
// a tip is as wide as its widest line and as tall as the lines it has.
class ToolTipUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
