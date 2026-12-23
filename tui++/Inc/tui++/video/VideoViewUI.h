#pragma once

#include <tui++/lookandfeel/ImageViewUI.h>

namespace tui::laf {

// The ImageView look extended with the video keys: Space pauses, Left/Right
// seek five seconds, Home rewinds and L toggles looping. Every other key falls
// through to the image navigation.
class VideoViewUI: public ImageViewUI {
protected:
  virtual void key_pressed(KeyEvent &e) override;
};

}
