#include <tui++/lookandfeel/BusyIndicatorUI.h>

#include <tui++/BusyIndicator.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <algorithm>

namespace tui::laf {

std::optional<Dimension> BusyIndicatorUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto const &indicator = static_cast<BusyIndicator const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto width = 0;
  for (auto const &frame : indicator.frames) {
    width = std::max(width, metrics->get_width(frame));
  }
  if (not indicator.frames.empty()) {
    width += metrics->get_char_width(' ');
  }
  width += metrics->get_width(indicator.label);
  return Dimension { width, metrics->get_line_height() };
}

void BusyIndicatorUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &indicator = static_cast<BusyIndicator const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto foreground = indicator.get_foreground_color();
  if (foreground) {
    g.set_foreground_color(foreground);
  }

  auto x = 0;
  if (not indicator.frames.empty()) {
    auto frame_width = 0;
    for (auto const &frame : indicator.frames) {
      frame_width = std::max(frame_width, metrics->get_width(frame));
    }
    g.draw_string(indicator.frames[indicator.frame_index], 0, 0);
    x = frame_width + metrics->get_char_width(' ');
  }
  if (not indicator.label.empty()) {
    g.draw_string(indicator.label, x, 0);
  }
}

}
