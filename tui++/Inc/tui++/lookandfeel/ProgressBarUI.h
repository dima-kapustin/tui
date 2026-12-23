#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/ChangeEvent.h>

namespace tui {
class ProgressBar;
}

namespace tui::laf {

// The look and interactions of a ProgressBar: the track, the fill or the
// indeterminate block, and the optional centered string. The component keeps
// the model, the orientation and the animation; this delegate paints, owns the
// theme keys "ProgressBar.TrackColor", "ProgressBar.FillColor",
// "ProgressBar.TextColor" and "ProgressBar.FilledTextColor", and repaints the
// bar on the model's ChangeEvent.
class ProgressBarUI: public ComponentUI {
  ProgressBar *bar = nullptr;
  ChangeListener model_listener;

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void model_changed(ChangeEvent &e);
};

}
