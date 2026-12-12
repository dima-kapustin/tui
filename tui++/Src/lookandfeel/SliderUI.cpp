#include <tui++/lookandfeel/SliderUI.h>

#include <tui++/Graphics.h>
#include <tui++/Orientation.h>
#include <tui++/Slider.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

void SliderUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  // The track is the component's foreground and the thumb its background:
  // the two colors a Component already carries, so the slider needs no
  // color fields of its own.
  LookAndFeel::install_colors(c.get(), "Slider.ThumbColor", "Slider.TrackColor");
}

void SliderUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &slider = static_cast<Slider const &>(*c);

  if (auto track = c->get_foreground_color()) {
    g.set_foreground_color(track);
    if (slider.get_orientation() == Orientation::VERTICAL) {
      g.draw_vline(slider.get_width() / 2, 0, slider.get_height());
    } else {
      g.draw_hline(0, slider.get_height() / 2, slider.get_width());
    }
  }

  // The thumb is a filled cell in the thumb color; the track color keeps the
  // thumb visible when a theme sets only one of the pair.
  auto thumb = slider.get_thumb_rect();
  auto color = c->get_background_color() ? c->get_background_color() : c->get_foreground_color();
  if (color and not thumb.empty()) {
    g.set_background_color(color);
    g.fill_rect(thumb);
  }

  // The model listener damages this rect and the new one, so a resize (whose
  // full repaint skips the listener) leaves an accurate previous thumb.
  slider.last_thumb_rect = thumb;
}

}
