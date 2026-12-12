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
  bool const rounded;

public:
  // `rounded` paints the corners with the arc glyphs on the text screen (the
  // stroke then lends its width to the pixel screen only) and with quarter
  // arcs on the graphic screen.
  LineBorder(Stroke const &stroke, std::optional<Color> const &line_color, std::optional<Color> const &background_color = { }, bool rounded = false) :
      stroke(stroke), line_color(line_color), background_color(background_color), rounded(rounded) {
  }

  Stroke get_stroke() const {
    return this->stroke;
  }

  std::optional<Color> const& get_line_color() const {
    return this->line_color;
  }

  std::optional<Color> const& get_background_color() const {
    return this->background_color;
  }

  bool is_rounded() const {
    return this->rounded;
  }

  virtual Insets get_border_insets(const Component &c) const override;

  virtual void paint_border(Component const &c, Graphics &g, int x, int y, int width, int height) const override;
};

}
