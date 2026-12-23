#pragma once

#include <tui++/Graphics.h>

namespace tui {

class SixelScreen;

// Rasterizes the drawing API into the SixelScreen's pixel framebuffer. All
// coordinates and sizes are in pixels: the SixelScreen reports its size in
// pixels, so components lay out and draw directly against individual pixels.
class SixelGraphics: public Graphics {
  SixelScreen &screen;

  int dx, dy;
  Rectangle clip;

  Stroke stroke = Stroke::LIGHT;

  Font font;

  std::optional<Color> foreground_color;
  std::optional<Color> background_color;

private:
  std::optional<Color> get_fill_color() const;
  std::optional<Color> get_line_color() const;

  // Returns the pixel rectangle (in this graphics' coordinates, offset by
  // dx/dy) clipped to the clip rect.
  Rectangle clipped(int x, int y, int width, int height) const;

  // Draws a solid pixel rectangle with the line color.
  void draw_pixel_rect(int x, int y, int width, int height);

  // Rasterizes the glyph for `code` at pixel (x, y) and composites it over the
  // framebuffer (the cell's background first, when one is set). INVERSE fills
  // the cell with the foreground and draws the glyph in the background (the
  // block caret); UNDERLINE adds a rule along the cell's bottom edge.
  void blit_glyph(char32_t code, int x, int y, std::optional<Attributes> const &attributes);

  int stroke_width() const;

public:
  SixelGraphics(SixelScreen &screen);
  SixelGraphics(SixelScreen &screen, const Rectangle &clip_rect, int dx, int dy);

public:
  virtual void clip_rect(int x, int y, int width, int height) override;

  virtual std::unique_ptr<Graphics> create();
  virtual std::unique_ptr<Graphics> create(int x, int y, int width, int height) override;

  virtual void draw_char(const Char &c, int x, int y, std::optional<Attributes> const &attributes = std::nullopt) override;

  virtual void draw_image(Image const &image, int x, int y, int width, int height) override;

  virtual void draw_hline(int x, int y, int length, std::optional<Attributes> const &attributes = std::nullopt) override;

  virtual void draw_rect(int x, int y, int width, int height) override;

  virtual void draw_rounded_rect(int x, int y, int width, int height) override;

  virtual void fill_rounded_rect(int x, int y, int width, int height) override;

  virtual void draw_polyline(std::span<PointF const> points, bool closed) override;

  virtual void draw_ellipse(PointF center, double rx, double ry) override;

  virtual void fill_triangle(PointF a, PointF b, PointF c) override;

  virtual void fill_ellipse(PointF center, double rx, double ry) override;

  virtual void fill_polygon(std::span<PointF const> points) override;

  virtual void draw_string(std::string_view str, int x, int y, std::optional<Attributes> const &attributes = std::nullopt) override;

  virtual void draw_vline(int x, int y, int length, std::optional<Attributes> const &attributes = std::nullopt) override;

  virtual void fill_rect(int x, int y, int width, int height) override;

  virtual void blend_rect(int x, int y, int width, int height, Color const &color, double opacity) override;

  virtual void push_opacity(int x, int y, int width, int height, double opacity) override;
  virtual void pop_opacity() override;

  virtual Rectangle get_clip_rect() const override;
  virtual void set_clip_rect(const Rectangle &rect) override;

  virtual bool hit_clip_rect(int x, int y, int width, int height) const override;

  virtual std::optional<Color> const& get_foreground_color() const override;
  virtual void set_foreground_color(std::optional<Color> const &color) override;

  virtual std::optional<Color> const& get_background_color() const override;
  virtual void set_background_color(std::optional<Color> const &color) override;

  virtual Font get_font() const override;
  virtual void set_font(const Font &font) override;

  virtual Stroke get_stroke() const override;
  virtual void set_stroke(Stroke stroke) override;

  virtual void translate(int dx, int dy) override;

  void flush();
};

}
