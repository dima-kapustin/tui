#pragma once

#include <tui++/Color.h>
#include <tui++/Stroke.h>

#include <tui++/border/AbstractBorder.h>

#include <memory>
#include <optional>

namespace tui {

class LineBorder: public AbstractBorder {
  Stroke const stroke;
  std::optional<Color> const line_color;
  std::optional<Color> background_color;

public:
  LineBorder(Stroke const &stroke, std::optional<Color> const &line_color, std::optional<Color> const &background_color = { }) :
      stroke(stroke), line_color(line_color), background_color(background_color) {
  }

  Stroke get_stroke() const {
    return this->stroke;
  }

  std::optional<Color> const& get_line_color() const {
    return this->line_color;
  }

  virtual Insets get_border_insets(const Component &c) const override;

  virtual void paint_border(const Component &c, Graphics &g, int x, int y, int width, int height) const override;
};

}
