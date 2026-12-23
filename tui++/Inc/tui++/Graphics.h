#pragma once

#include <tui++/Font.h>
#include <tui++/Color.h>
#include <tui++/Stroke.h>
#include <tui++/Point.h>
#include <tui++/Rectangle.h>
#include <tui++/Attributes.h>

#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace tui {

class Char;
class Hyperlink;
class Image;

class Graphics {
public:
  virtual ~Graphics() {
  }

  virtual std::unique_ptr<Graphics> create(int x, int y, int width, int height) = 0;
  std::unique_ptr<Graphics> create(Rectangle const &rect) {
    return create(rect.x, rect.y, rect.width, rect.height);
  }

  virtual void clip_rect(int x, int y, int width, int height) = 0;
  void clip_rect(Rectangle const &rect) {
    clip_rect(rect.x, rect.y, rect.width, rect.height);
  }

  virtual void draw_char(Char const &c, int x, int y, std::optional<Attributes> const &attributes = std::nullopt) = 0;

  virtual void draw_hline(int x, int y, int length, std::optional<Attributes> const &attributes = std::nullopt) = 0;

  virtual void draw_rect(int x, int y, int width, int height) = 0;
  void draw_rect(Rectangle const &rect) {
    draw_rect(rect.x, rect.y, rect.width, rect.height);
  }
  virtual void draw_rounded_rect(int x, int y, int width, int height) = 0;
  void draw_rounded_rect(Rectangle const &rect) {
    draw_rounded_rect(rect.x, rect.y, rect.width, rect.height);
  }
  // Fills the interior of a rounded rectangle; a backend without pixel
  // corners fills the plain rectangle.
  virtual void fill_rounded_rect(int x, int y, int width, int height) {
    fill_rect(x, y, width, height);
  }
  void fill_rounded_rect(Rectangle const &rect) {
    fill_rounded_rect(rect.x, rect.y, rect.width, rect.height);
  }

  // Strokes an open or closed polyline through `points` in the backend's
  // units with the current stroke and line color. Stroke::DASHED draws solid,
  // like the rectangle primitives; callers that need a dash pattern split the
  // path into dash polylines. A backend without pixels inherits this no-op.
  virtual void draw_polyline(std::span<PointF const> points, bool closed) {
    (void)points;
    (void)closed;
  }

  // Strokes the ellipse centred at `center` with radii `rx`, `ry` in the
  // backend's units with the current stroke and line color, under the same
  // stroke rules as draw_polyline. A backend without pixels inherits this
  // no-op.
  virtual void draw_ellipse(PointF center, double rx, double ry) {
    (void)center;
    (void)rx;
    (void)ry;
  }

  // Fills the triangle with the fill color (the background color when set,
  // otherwise the foreground). A backend without pixels inherits this no-op.
  virtual void fill_triangle(PointF a, PointF b, PointF c) {
    (void)a;
    (void)b;
    (void)c;
  }

  // Fills the ellipse centred at `center` with radii `rx`, `ry` with the fill
  // color. A backend without pixels inherits this no-op.
  virtual void fill_ellipse(PointF center, double rx, double ry) {
    (void)center;
    (void)rx;
    (void)ry;
  }

  // Fills the polygon through `points` with the fill color. A backend without
  // pixels inherits this no-op.
  virtual void fill_polygon(std::span<PointF const> points) {
    (void)points;
  }

  virtual void draw_string(std::string_view str, int x, int y, std::optional<Attributes> const &attributes = std::nullopt) = 0;

  virtual void draw_vline(int x, int y, int length, std::optional<Attributes> const &attributes = std::nullopt) = 0;

  virtual void fill_rect(int x, int y, int width, int height) = 0;
  void fill_rect(Rectangle const &rect) {
    fill_rect(rect.x, rect.y, rect.width, rect.height);
  }

  /**
   * Composites a translucent `color` over the content already drawn in the
   * rectangle: unlike fill_rect, which replaces the content, the content stays
   * visible, shifted towards `color` by `opacity` (0 leaves it as it is, 1
   * paints the color solid). This is the primitive drop shadows are painted
   * with (see Shadow). Like every other draw it is clipped to this graphics'
   * clip rectangle.
   */
  virtual void blend_rect(int x, int y, int width, int height, Color const &color, double opacity) = 0;
  void blend_rect(Rectangle const &rect, Color const &color, double opacity) {
    blend_rect(rect.x, rect.y, rect.width, rect.height, color, opacity);
  }

  // Starts a compositing group: the target content `rect` holds now is saved,
  // every draw until pop_opacity() lands on the target, and pop_opacity()
  // mixes the group over the saved content by `opacity` (0 keeps the saved
  // content, 1 keeps the group). Calls nest. A backend that cannot composite
  // inherits the no-op pair.
  virtual void push_opacity(int x, int y, int width, int height, double opacity) {
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)opacity;
  }
  void push_opacity(Rectangle const &rect, double opacity) {
    push_opacity(rect.x, rect.y, rect.width, rect.height, opacity);
  }

  // Ends the innermost push_opacity() group and composites it over the target.
  virtual void pop_opacity() {
  }

  // Draws `image` scaled into the given rectangle.
  //
  //   - A backend with no pixels inherits this no-op; the caller paints its
  //     placeholder instead, sized by TextMetrics::get_image_size.
  virtual void draw_image(Image const &image, int x, int y, int width, int height) {
    (void)image;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
  }
  void draw_image(Image const &image, Rectangle const &rect) {
    draw_image(image, rect.x, rect.y, rect.width, rect.height);
  }

  virtual Rectangle get_clip_rect() const = 0;
  virtual void set_clip_rect(Rectangle const &rect) = 0;
  void set_clip_rect(int x, int y, int width, int height) {
    set_clip_rect( { x, y, width, height });
  }

  virtual bool hit_clip_rect(int x, int y, int width, int height) const = 0;
  bool hit_clip_rect(Rectangle const &rect) const {
    return hit_clip_rect(rect.x, rect.y, rect.width, rect.height);
  }

  virtual std::optional<Color> const& get_foreground_color() const = 0;
  virtual void set_foreground_color(std::optional<Color> const &color) = 0;

  virtual std::optional<Color> const& get_background_color() const = 0;
  virtual void set_background_color(std::optional<Color> const &color) = 0;

  void set_color(std::optional<Color> const &color) {
    set_foreground_color(color);
    set_background_color(color);
  }

  // The OSC 8 link the following text draws carry. The text backend attaches
  // it to the cells it draws; a backend whose output has no terminal links
  // (sixel pixels) inherits this no-op.
  virtual void set_hyperlink(std::shared_ptr<Hyperlink const> const &link) {
    (void)link;
  }

  virtual std::shared_ptr<Hyperlink const> get_hyperlink() const {
    return { };
  }

  virtual Font get_font() const = 0;
  virtual void set_font(Font const &font) = 0;

  virtual Stroke get_stroke() const = 0;
  virtual void set_stroke(Stroke stroke) = 0;

  virtual void translate(int dx, int dy) = 0;
};

}
