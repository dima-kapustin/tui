#include <tui++/lookandfeel/ToolTipUI.h>

#include <tui++/ToolTip.h>

#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <string_view>

namespace tui::laf {

namespace {

Insets tool_tip_margin(Component const &c) {
  return LookAndFeel::get<Insets>(&c, "ToolTip.Margin", Insets { 0, 1, 0, 1 });
}

}

void ToolTipUI::install_ui(std::shared_ptr<Component> const &c) {
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "ToolTip.BackgroundColor", "ToolTip.ForegroundColor");
  LookAndFeel::install_border(c.get(), "ToolTip.Border");
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "ToolTip.CornerRadius", 0));
}

std::optional<Dimension> ToolTipUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto const *tip = static_cast<ToolTip const*>(c.get());
  auto margin = tool_tip_margin(*c);
  auto insets = c->get_insets();
  auto size = screen.get_text_metrics()->get_size(tip->get_tip_text());
  return Dimension {
      insets.left + margin.left + size.width + margin.right + insets.right,
      insets.top + margin.top + size.height + margin.bottom + insets.bottom };
}

void ToolTipUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const *tip = static_cast<ToolTip const*>(c.get());
  auto margin = tool_tip_margin(*c);
  auto insets = c->get_insets();
  auto line_height = screen.get_text_metrics()->get_line_height();
  auto text = std::string_view { tip->get_tip_text() };
  auto x = insets.left + margin.left;
  auto y = insets.top + margin.top;

  g.set_foreground_color(c->get_foreground_color());
  for (auto start = std::size_t { 0 };;) {
    auto end = text.find('\n', start);
    g.draw_string(text.substr(start, end == std::string_view::npos ? text.size() - start : end - start), x, y);
    if (end == std::string_view::npos) {
      break;
    }
    start = end + 1;
    y += line_height;
  }
}

}
