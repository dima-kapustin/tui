#pragma once

#include <tui++/Color.h>
#include <tui++/SignalWave.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>
#include <optional>

namespace tui::laf {

// The text look of a SignalWave: one column per text cell, the cells between
// the centre line and the sample filled with the state color, so the wave
// needs no sub-cell glyph from the terminal font. The component keeps the
// level, the phase time and the state; this delegate reads the state colors
// and the cell-based wave metrics from the theme ("SignalWave.ActiveColor",
// "MutedColor", "IdleColor", "BackgroundColor", "Height", "WaveLength",
// "ScrollSpeed").
class SignalWaveUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

  // The state's color, falling back to the component's foreground.
  std::optional<Color> get_wave_color(SignalWave const &wave) const;

  // Both in text cells; the sixel delegate scales them by its cell width.
  int get_wave_length(SignalWave const &wave) const;
  int get_scroll_speed(SignalWave const &wave) const;
};

}
