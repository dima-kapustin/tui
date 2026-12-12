#include <tui++/lookandfeel/LevelBarUI.h>

#include <tui++/Graphics.h>
#include <tui++/audio/LevelBar.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>

namespace tui::laf {

void LevelBarUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  c->set_opaque(true);
  // The track is the component's background and the level its foreground, the
  // two colors a Component already carries.
  LookAndFeel::install_colors(c.get(), "LevelBar.TrackColor",
                              "LevelBar.LevelColor");
}

void LevelBarUI::paint(Graphics &g,
                       std::shared_ptr<const Component> const &c) const {
  auto const &bar = static_cast<LevelBar const &>(*c);
  auto const width = bar.get_width();
  auto const height = bar.get_height();
  auto const level = std::clamp(bar.get_level(), 0.0, 1.0);

  if (auto track = c->get_background_color()) {
    g.set_background_color(track);
    g.fill_rect(0, 0, width, height);
  }

  if (auto fill_color = c->get_foreground_color()) {
    g.set_background_color(fill_color);
    if (bar.get_orientation() == Orientation::VERTICAL) {
      auto const fill = int(std::lround(level * height));
      if (fill > 0) {
        g.fill_rect(0, height - fill, width, fill);
      }
    } else {
      auto const fill = int(std::lround(level * width));
      if (fill > 0) {
        g.fill_rect(0, 0, fill, height);
      }
    }
  }
}

}
