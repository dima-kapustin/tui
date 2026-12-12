#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui::laf {

// The look of a LevelBar: the track and the filled level. The component keeps
// the level and the orientation; this delegate paints and owns the theme
// colors ("LevelBar.TrackColor", "LevelBar.LevelColor").
class LevelBarUI : public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void
  paint(Graphics &g,
        std::shared_ptr<const Component> const &c) const override;
};

}
