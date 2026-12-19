#pragma once

#include <tui++/lookandfeel/PanelUI.h>

#include <memory>

namespace tui {
class ColorChooser;
}

namespace tui::laf {

// The color chooser pane's face and frame: the pane is opaque so it covers
// the editor under its popup, and the light border is its own box inside a
// dialog or around the popup.
class ColorChooserUI: public PanelUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override {
    ComponentUI::install_ui(c);
    c->set_opaque(true);
    LookAndFeel::install_colors(c.get(), "ColorChooser.BackgroundColor", "ColorChooser.ForegroundColor");
    LookAndFeel::install_border(c.get(), "ColorChooser.Border");
    LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "ColorChooser.CornerRadius", 0));
  }
};

}
