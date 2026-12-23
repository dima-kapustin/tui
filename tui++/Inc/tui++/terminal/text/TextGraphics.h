#pragma once

#include <tui++/Graphics.h>

namespace tui {

class TextScreen;

class TextGraphics: public Graphics {
  struct BoxCharacters {
    Char top_left;
    Char top;
    Char top_right;
    Char right;
    Char bottom_right;
    Char bottom;
    Char bottom_left;
    Char left;
    Char horizontal;
    Char vertical;
  };

  static BoxCharacters LIGHT_BOX;
  static BoxCharacters HEAVY_BOX;
  static BoxCharacters DOUBLE_BOX;
  static BoxCharacters ROUNDED_LIGHT_BOX;

  static const BoxCharacters& get_box_chars(Stroke stroke);

private:
  TextScreen &screen;

  Font font;
  int dx, dy;
  Rectangle clip;

  Stroke stroke = Stroke::LIGHT;

  std::optional<Color> foreground_color;
  std::optional<Color> background_color;
  std::optional<Attributes> attributes;
  std::shared_ptr<Hyperlink const> hyperlink;

public:
  TextGraphics(TextScreen &screen);
  TextGraphics(TextScreen &screen, const Rectangle &clip_rect, int dx, int dy);

private:
  void reset(const Rectangle &r);

  void update_attributes();

  void draw_rect(int x, int y, int width, int height, const BoxCharacters &chars);

public:
  virtual void clip_rect(int x, int y, int width, int height) override;

  virtual std::unique_ptr<Graphics> create();

  virtual std::unique_ptr<Graphics> create(int x, int y, int width, int height) override;

  virtual void draw_char(const Char &c, int x, int y, std::optional<Attributes> const &attributes = std::nullopt) override;

  virtual void draw_image(Image const &image, int x, int y, int width, int height) override;

  virtual void draw_hline(int x, int y, int length, std::optional<Attributes> const &attributes = std::nullopt) override;

  virtual void draw_rect(int x, int y, int width, int height) override;

  virtual void draw_rounded_rect(int x, int y, int width, int height) override;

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

  virtual void set_hyperlink(std::shared_ptr<Hyperlink const> const &link) override;
  virtual std::shared_ptr<Hyperlink const> get_hyperlink() const override;

  virtual Stroke get_stroke() const override;
  virtual void set_stroke(Stroke stroke) override;

  virtual void translate(int dx, int dy) override;

  void flush();
};

}
