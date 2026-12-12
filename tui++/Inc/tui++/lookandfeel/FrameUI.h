#pragma once

#include <tui++/Component.h>

#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

class FrameUI: public ComponentUI {
  virtual void install_ui(std::shared_ptr<Component> const &c) override {
    // A frame is a window with a face of its own: the surface its content sits
    // on. Without it the frame is transparent, and a shadow over cells the
    // program never painted has no color to blend against when the terminal
    // does not report its own background. The frame's border belongs to the
    // window decoration on the root pane (see RootPane::install_decoration),
    // where the chrome's title strip shares its top row.
    LookAndFeel::install_colors(c.get(), "Frame.BackgroundColor", "Frame.ForegroundColor");
  }
};

}

