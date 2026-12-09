#pragma once

#include <tui++/Component.h>

#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

class FrameUI: public ComponentUI {
  virtual void install_ui(std::shared_ptr<Component> const &c) override {
    // A frame is a window with a face of its own: the surface its content sits
    // on. Without it the frame is transparent, and a shadow over cells the
    // program never painted has no color to blend against when the terminal
    // does not report its own background. The border is a theme key so a theme
    // file (and the theme editor) can replace it.
    LookAndFeel::install_colors(c.get(), "Frame.BackgroundColor", "Frame.ForegroundColor");
    LookAndFeel::install_border(c.get(), "Frame.Border");
  }
};

}

