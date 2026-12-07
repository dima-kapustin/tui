#pragma once

#include <tui++/Component.h>

#include <tui++/border/LineBorder.h>

#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

class FrameUI: public ComponentUI {
  virtual void install_ui(std::shared_ptr<Component> const &c) override {
    // A frame is a window with a face of its own: the surface its content sits
    // on. Without it the frame is transparent, and a shadow over cells the
    // program never painted has no color to blend against when the terminal
    // does not report its own background.
    LookAndFeel::install_colors(c.get(), "Frame.BackgroundColor", "Frame.ForegroundColor");
//    c->set_border(std::make_shared<LineBorder>(Stroke::DOUBLE, CYAN_COLOR, BLUE_COLOR));
    c->set_border(std::make_shared<LineBorder>(Stroke::DOUBLE, Color { 0, 255, 255 }, Color { 0, 0, 255 }));
  }
};

}

