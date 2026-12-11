#pragma once

#include <tui++/border/AbstractBorder.h>

#include <tui++/Color.h>

#include <optional>

namespace tui::laf {

class ButtonBorder: public AbstractBorder {
public:
  // How much of a frame the bezel draws. EDGES is the character-cell look:
  // one cell on the left and right of the label, carrying the outline glyphs
  // -- `[ label ]`, or `{ label }` for the default button -- and no row of its
  // own, so a one-row button stays one row. The pixel backends keep the full
  // BOX: their 1px lines cost no row of content.
  enum class Shape {
    EDGES,
    BOX
  };

  ButtonBorder(std::optional<Color> const &shadow_color, std::optional<Color> const &dark_shadow_color, std::optional<Color> const &highlight_color, std::optional<Color> const &light_highlight_color, Shape shape = Shape::BOX) :
      shadow_color(shadow_color), dark_shadow_color(dark_shadow_color), highlight_color(highlight_color), light_highlight_color(light_highlight_color), shape(shape) {
  }

public:
  virtual Insets get_border_insets(Component const &c) const override;

  virtual void paint_border(Component const &c, Graphics &g, int x, int y, int width, int height) const override;

  std::optional<Color> get_shadow_color(Component const &c) const;
  std::optional<Color> get_dark_shadow_color(Component const &c) const;
  std::optional<Color> get_highlight_color(Component const &c) const;
  std::optional<Color> get_light_highlight_color(Component const &c) const;

private:
  // The frame of a BOX state: the color of its leading edges (the top row and
  // the left column) and the color of its trailing ones.
  void paint_frame(Graphics &g, int w, int h, std::optional<Color> const &leading, std::optional<Color> const &trailing) const;

  // The EDGES outline: the two bracket glyph columns beside the label, with
  // braces for the default button, centered on the label's row. The graphics
  // colors are the face's own (the highlight included); a momentary press
  // overrides them with the dark shadow.
  void paint_brackets(Component const &c, Graphics &g, int w, int h, bool is_momentary, bool is_default) const;

  void paint_bezel(Component const &c, Graphics &g, int x, int y, int width, int height, bool is_pressed, bool is_momentary, bool is_default) const;

private:
  std::optional<Color> shadow_color;
  std::optional<Color> dark_shadow_color;
  std::optional<Color> highlight_color;
  std::optional<Color> light_highlight_color;
  Shape shape = Shape::BOX;
};

}
