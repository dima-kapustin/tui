#pragma once

#include <tui++/lookandfeel/SignalWaveUI.h>

namespace tui::laf {

// The sixel look of a SignalWave: the cell-based metrics become pixels, and
// the wave is a one-pixel column per screen column instead of a text glyph.
class SixelSignalWaveUI: public SignalWaveUI {
public:
  virtual std::optional<Dimension> get_preferred_size(
      std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
