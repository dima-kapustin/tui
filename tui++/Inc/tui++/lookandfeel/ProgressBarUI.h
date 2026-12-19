#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

namespace tui::laf {

// The look of a ProgressBar: the track, the fill or the indeterminate block,
// and the optional centered string. The component keeps the model, the
// orientation and the animation; this delegate paints and owns the theme keys
// "ProgressBar.TrackColor", "ProgressBar.FillColor", "ProgressBar.TextColor"
// and "ProgressBar.FilledTextColor".
class ProgressBarUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
