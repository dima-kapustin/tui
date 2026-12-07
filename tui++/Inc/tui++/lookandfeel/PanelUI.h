#pragma once

#include <tui++/Graphics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

// The look of a Panel: its face when a theme or the program gives it one, and
// the text color its custom-painted children inherit (a plain program-painted
// label uses the panel's foreground).
class PanelUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override {
    LookAndFeel::install_colors(c.get(), "Panel.BackgroundColor", "Panel.ForegroundColor");
  }

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
    g.set_foreground_color(c->get_foreground_color());
  }
};

}
