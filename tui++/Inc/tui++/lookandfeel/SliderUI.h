#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui::laf {

// The look of a Slider: the track line and the thumb block. The slider keeps
// its model, hit testing and drag behavior; this delegate paints and owns the
// theme colors ("Slider.TrackColor", "Slider.ThumbColor").
class SliderUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
