#pragma once

#include <tui++/border/AbstractBorder.h>
#include <tui++/border/LineBorder.h>

#include <tui++/Color.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/Insets.h>

#include <memory>
#include <optional>
#include <string>

namespace tui {

class Component;
class Graphics;

// A single-line border with an optional title embedded in its top edge. The
// line is one geometry for both states; only its color changes while the
// component (or a descendant) holds the focus. The title has its own
// foreground and background per state; an unset background leaves the line
// visible behind the title. The title sits left, centered or right in the
// top line.
class TitledBorder: public AbstractBorder {
  std::shared_ptr<LineBorder> line;
  std::optional<Color> focused_color;
  std::string title;
  std::optional<Color> title_color;
  std::optional<Color> focused_title_color;
  std::optional<Color> title_background_color;
  std::optional<Color> title_focused_background_color;
  HorizontalAlignment title_alignment;

public:
  TitledBorder(std::shared_ptr<LineBorder> line,
               std::optional<Color> focused_color,
               std::string title = { },
               std::optional<Color> title_color = { },
               std::optional<Color> focused_title_color = { },
               std::optional<Color> title_background_color = { },
               std::optional<Color> title_focused_background_color = { },
               HorizontalAlignment title_alignment = HorizontalAlignment::LEFT);

  Insets get_border_insets(Component const &c) const override;
  void paint_border(Component const &c, Graphics &g, int x, int y, int width, int height) const override;
};

}
