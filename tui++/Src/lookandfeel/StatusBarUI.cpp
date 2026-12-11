#include <tui++/lookandfeel/StatusBarUI.h>

#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/StatusBar.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

namespace {

std::optional<Color> message_foreground(StatusBar::Severity severity) {
  switch (severity) {
  case StatusBar::Severity::INFO:
    return LookAndFeel::get<std::optional<Color>>("StatusBar.InfoForegroundColor");
  case StatusBar::Severity::WARN:
    return LookAndFeel::get<std::optional<Color>>("StatusBar.WarnForegroundColor");
  case StatusBar::Severity::ERROR:
    return LookAndFeel::get<std::optional<Color>>("StatusBar.ErrorForegroundColor");
  }
  return std::nullopt;
}

}

void StatusBarUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "StatusBar.BackgroundColor", "StatusBar.ForegroundColor");
}

std::optional<Dimension> StatusBarUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto const &bar = static_cast<StatusBar const&>(*c);
  auto metrics = screen.get_text_metrics();
  auto width = metrics->get_width(bar.get_text(StatusBar::Slot::START))
               + metrics->get_width(bar.visible_center_text())
               + metrics->get_width(bar.get_text(StatusBar::Slot::END));
  return Dimension { width, metrics->get_line_height() };
}

void StatusBarUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &bar = static_cast<StatusBar const&>(*c);
  auto metrics = screen.get_text_metrics();
  auto width = c->get_width();

  // The end slot owns the right edge, the start slot takes what remains of it,
  // and the center is elided into the gap between them.
  auto end = metrics->elide(bar.get_text(StatusBar::Slot::END), width);
  auto end_width = metrics->get_width(end);
  auto start = metrics->elide(bar.get_text(StatusBar::Slot::START), width - end_width);
  auto start_width = metrics->get_width(start);

  if (auto foreground = c->get_foreground_color()) {
    g.set_foreground_color(foreground);
  }
  if (not start.empty()) {
    g.draw_string(start, 0, 0);
  }
  if (not end.empty()) {
    g.draw_string(end, width - end_width, 0);
  }

  auto middle_width = width - start_width - end_width;
  if (middle_width <= 0 or bar.visible_center_text().empty()) {
    return;
  }

  auto center = metrics->elide(bar.visible_center_text(), middle_width);
  if (center.empty()) {
    return;
  }
  if (bar.has_message()) {
    if (auto foreground = message_foreground(bar.get_severity())) {
      g.set_foreground_color(foreground);
    }
  }
  g.draw_string(center, start_width + (middle_width - metrics->get_width(center)) / 2, 0);
}

}
