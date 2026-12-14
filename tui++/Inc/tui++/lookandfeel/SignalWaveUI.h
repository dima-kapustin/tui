#pragma once

#include <tui++/Color.h>
#include <tui++/SignalWave.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>
#include <optional>

namespace tui::laf {

// The text look of a SignalWave. Braille (the default) draws one text row:
// each cell is a 2x4 dot grid, so a cell carries two bars of the level
// history. The bars advance ScrollSpeed dots per second (one text cell per two
// dots): the strip grows from the left while the history is shorter than the
// width, then scrolls. Four dot rows cannot resolve a continuous amplitude, so
// each sample's level picks a dot-row span instead: a baseline dot, then one
// more row per step up to the whole grid. CELLS fills a five-row band of
// centered bars instead, for terminal fonts without braille. The component
// keeps the history, the phase time and the state; this delegate reads the
// state colors and the cell-based wave metrics from the theme
// ("SignalWave.ActiveColor", "MutedColor", "IdleColor", "BackgroundColor",
// "Style", "Height", "ScrollSpeed").
class SignalWaveUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

  // The state's color, falling back to the component's foreground.
  std::optional<Color> get_wave_color(SignalWave const &wave) const;

  // In text cells; the sixel delegate scales it by its cell width.
  int get_scroll_speed(SignalWave const &wave) const;
};

}
