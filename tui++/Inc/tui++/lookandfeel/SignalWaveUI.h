#pragma once

#include <tui++/Color.h>
#include <tui++/SignalWave.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>
#include <optional>

namespace tui::laf {

// The text look of a SignalWave. Braille (the default) draws one text row:
// each cell is a 2x4 dot grid, so the level history becomes two samples per
// cell with vertical runs joining them. The trace advances ScrollSpeed dots
// per second (one text cell per two dots): it grows from the left while the
// history is shorter than the strip, then scrolls. Four dot rows cannot
// resolve a continuous amplitude, so each sample's level picks a dot-row span
// and the crests climb a row per step. CELLS fills a five-row band of cell
// backgrounds instead, for terminal fonts without braille. The component
// keeps the history, the phase time and the state; this delegate reads the
// state colors and the cell-based wave metrics from the theme
// ("SignalWave.ActiveColor", "MutedColor", "IdleColor", "BackgroundColor",
// "Style", "Height", "WaveLength", "ScrollSpeed").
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
