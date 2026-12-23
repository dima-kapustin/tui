#include <tui++/terminal/sixel/SixelGraphics.h>
#include <tui++/terminal/sixel/SixelScreen.h>
#include <tui++/terminal/sixel/SixelFont.h>

#include <tui++/Image.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/util/utf-8.h>
#include <tui++/util/unicode.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <span>
#include <vector>

namespace tui {

namespace {

// "#RRGGBB", the format the log lines use for colors.
std::string color_hex(Color const &color) {
  char buffer[8];
  std::snprintf(buffer, sizeof buffer, "#%02X%02X%02X", int(color.red()), int(color.green()), int(color.blue()));
  return buffer;
}


double segment_distance(double px, double py, PointF const &a, PointF const &b) {
  auto const dx = b.x - a.x;
  auto const dy = b.y - a.y;
  auto const length2 = dx * dx + dy * dy;
  auto const t = length2 > 0.0 ? std::clamp(((px - a.x) * dx + (py - a.y) * dy) / length2, 0.0, 1.0) : 0.0;
  return std::hypot(px - (a.x + dx * t), py - (a.y + dy * t));
}

// Per-pixel coverage on the pixel-index grid: a coordinate names a pixel and
// strokes cover it by how close its centre lies to the ideal path. Coverage is
// blended once per pixel so overlapping segments do not darken the join.
class Coverage {
  Rectangle area { };
  int width = 0;
  int height = 0;
  std::vector<float> cells;

public:
  Coverage(Rectangle const &clip, double min_x, double min_y, double max_x, double max_y) {
    auto const left = std::max(clip.x, int(std::floor(min_x)));
    auto const top = std::max(clip.y, int(std::floor(min_y)));
    auto const right = std::min(clip.right(), int(std::ceil(max_x)) + 1);
    auto const bottom = std::min(clip.bottom(), int(std::ceil(max_y)) + 1);
    if (left < right and top < bottom) {
      area = { left, top, right - left, bottom - top };
      width = area.width;
      height = area.height;
      cells.assign(std::size_t(width * height), 0.0f);
    }
  }

  bool empty() const {
    return cells.empty();
  }

  struct EllipseSample {
    double q;
    double distance;
  };

  static EllipseSample ellipse_sample(double dx, double dy, double rx, double ry) {
    auto const q = std::hypot(dx / rx, dy / ry);
    auto const distance = q > 1e-9 ? std::hypot(dx, dy) * std::abs(1.0 - 1.0 / q) : std::min(rx, ry);
    return { q, distance };
  }

  void add(int x, int y, double value) {
    if (empty() or x < area.x or x >= area.right() or y < area.y or y >= area.bottom()) {
      return;
    }
    auto &cell = cells[std::size_t((y - area.y) * width + (x - area.x))];
    cell = std::max(cell, float(std::clamp(value, 0.0, 1.0)));
  }

  void add_segment(PointF const &a, PointF const &b, double stroke_width) {
    if (empty()) {
      return;
    }
    auto const half = std::max(0.5, stroke_width / 2.0);
    auto const reach = half + 0.5;
    auto const left = std::max(area.x, int(std::floor(std::min(a.x, b.x) - reach)));
    auto const right = std::min(area.right(), int(std::ceil(std::max(a.x, b.x) + reach)) + 1);
    auto const top = std::max(area.y, int(std::floor(std::min(a.y, b.y) - reach)));
    auto const bottom = std::min(area.bottom(), int(std::ceil(std::max(a.y, b.y) + reach)) + 1);
    for (auto y = top; y < bottom; ++y) {
      for (auto x = left; x < right; ++x) {
        add(x, y, half + 0.5 - segment_distance(double(x), double(y), a, b));
      }
    }
  }

  void add_polyline(std::span<PointF const> points, bool closed, double stroke_width) {
    for (auto i = std::size_t { 0 }; i + 1 < points.size(); ++i) {
      add_segment(points[i], points[i + 1], stroke_width);
    }
    if (closed and points.size() > 2) {
      add_segment(points.back(), points.front(), stroke_width);
    }
  }

  static double rounded_rect_inside(double x, double y, double left, double top, double width, double height,
                                    double radius) {
    auto const qx = std::abs(x - (left + width / 2.0)) - (width / 2.0 - radius);
    auto const qy = std::abs(y - (top + height / 2.0)) - (height / 2.0 - radius);
    auto const outside = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0));
    auto const inside = std::min(std::max(qx, qy), 0.0);
    return radius - (outside + inside);
  }

  // Fills the rounded rectangle with the same cell coordinates as
  // draw_rounded_rect/fill_rounded_rect: the box's top-left cell is [left, top].
  void add_rounded_rect(double left, double top, double width, double height, double radius) {
    radius = std::clamp(radius, 0.0, std::min(width, height) / 2.0);
    for (auto y = area.y; y < area.bottom(); ++y) {
      for (auto x = area.x; x < area.right(); ++x) {
        auto const inside = rounded_rect_inside(double(x), double(y), left, top, width, height, radius);
        add(x, y, 0.5 + inside);
      }
    }
  }

  void add_rounded_rect_stroke(double left, double top, double width, double height, double radius, double stroke_width) {
    radius = std::clamp(radius, 0.0, std::min(width, height) / 2.0);
    for (auto y = area.y; y < area.bottom(); ++y) {
      for (auto x = area.x; x < area.right(); ++x) {
        auto const inside = rounded_rect_inside(double(x), double(y), left, top, width, height, radius);
        add(x, y, 0.5 + std::min(inside, stroke_width - inside));
      }
    }
  }

  void add_ellipse(double cx, double cy, double rx, double ry, double stroke_width) {
    if (empty()) {
      return;
    }
    auto const safe_rx = std::max(0.5, rx);
    auto const safe_ry = std::max(0.5, ry);
    auto const half = std::max(0.5, stroke_width / 2.0);
    auto const reach = half + 0.5;
    auto const left = std::max(area.x, int(std::floor(cx - safe_rx - reach)));
    auto const right = std::min(area.right(), int(std::ceil(cx + safe_rx + reach)) + 1);
    auto const top = std::max(area.y, int(std::floor(cy - safe_ry - reach)));
    auto const bottom = std::min(area.bottom(), int(std::ceil(cy + safe_ry + reach)) + 1);
    for (auto y = top; y < bottom; ++y) {
      for (auto x = left; x < right; ++x) {
        auto const sample = ellipse_sample(double(x) - cx, double(y) - cy, safe_rx, safe_ry);
        add(x, y, half + 0.5 - sample.distance);
      }
    }
  }

  // Coverage follows the nearest side; a pixel near a sharp corner reads the
  // closest side alone, which slightly softens acute corners.
  void add_triangle(PointF const &a, PointF const &b, PointF const &c) {
    if (empty()) {
      return;
    }
    auto const orientation = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::abs(orientation) < 1e-9) {
      return;
    }
    auto const sign = orientation > 0.0 ? 1.0 : -1.0;
    auto const side = [&](PointF const &p, PointF const &q, double x, double y) {
      return sign * ((q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x));
    };
    for (auto y = area.y; y < area.bottom(); ++y) {
      for (auto x = area.x; x < area.right(); ++x) {
        auto const px = double(x);
        auto const py = double(y);
        auto const inside = side(a, b, px, py) >= 0.0 and side(b, c, px, py) >= 0.0 and side(c, a, px, py) >= 0.0;
        auto const distance = std::min({ segment_distance(px, py, a, b), segment_distance(px, py, b, c), segment_distance(px, py, c, a) });
        add(x, y, inside ? 0.5 + distance : 0.5 - distance);
      }
    }
  }

  void add_fill_ellipse(double cx, double cy, double rx, double ry) {
    if (empty()) {
      return;
    }
    auto const safe_rx = std::max(0.5, rx);
    auto const safe_ry = std::max(0.5, ry);
    for (auto y = area.y; y < area.bottom(); ++y) {
      for (auto x = area.x; x < area.right(); ++x) {
        auto const sample = ellipse_sample(double(x) - cx, double(y) - cy, safe_rx, safe_ry);
        add(x, y, 0.5 + (sample.q <= 1.0 ? sample.distance : -sample.distance));
      }
    }
  }

  void add_fill_polygon(std::span<PointF const> points) {
    if (empty() or points.size() < 3) {
      return;
    }
    auto const count = std::size_t(width * height);
    auto nearest = std::vector<float>(count, 1.0f);
    for (auto i = std::size_t { 0 }, j = points.size() - 1; i < points.size(); j = i++) {
      auto const &a = points[j];
      auto const &b = points[i];
      auto const left = std::max(area.x, int(std::floor(std::min(a.x, b.x) - 1.0)));
      auto const right = std::min(area.right(), int(std::ceil(std::max(a.x, b.x) + 1.0)) + 1);
      auto const top = std::max(area.y, int(std::floor(std::min(a.y, b.y) - 1.0)));
      auto const bottom = std::min(area.bottom(), int(std::ceil(std::max(a.y, b.y) + 1.0)) + 1);
      for (auto y = top; y < bottom; ++y) {
        for (auto x = left; x < right; ++x) {
          auto &slot = nearest[std::size_t((y - area.y) * width + (x - area.x))];
          slot = std::min(slot, float(segment_distance(double(x), double(y), a, b)));
        }
      }
    }
    auto crossings = std::vector<double> { };
    crossings.reserve(points.size());
    for (auto row = 0; row < height; ++row) {
      auto const py = double(area.y + row);
      crossings.clear();
      for (auto i = std::size_t { 0 }, j = points.size() - 1; i < points.size(); j = i++) {
        auto const &a = points[j];
        auto const &b = points[i];
        if ((a.y <= py) != (b.y <= py)) {
          crossings.push_back(a.x + (b.x - a.x) * (py - a.y) / (b.y - a.y));
        }
      }
      std::sort(crossings.begin(), crossings.end());
      auto next = std::size_t { 0 };
      for (auto x = area.x; x < area.right(); ++x) {
        while (next < crossings.size() and x >= int(std::ceil(crossings[next]))) {
          ++next;
        }
        auto const in = (next % 2) == 1;
        auto const index = std::size_t(row * width + (x - area.x));
        auto const distance = double(nearest[index]);
        add(x, area.y + row, distance >= 0.5 ? (in ? 1.0 : 0.0) : (in ? 0.5 + distance : 0.5 - distance));
      }
    }
  }

  void apply(SixelScreen &screen, Color const &color) const {
    if (empty()) {
      return;
    }
    for (auto row = 0; row < height; ++row) {
      auto x = 0;
      while (x < width) {
        auto const value = cells[std::size_t(row * width + x)];
        if (value <= 0.01) {
          ++x;
          continue;
        }
        if (value >= 0.995) {
          auto end = x + 1;
          while (end < width and cells[std::size_t(row * width + end)] >= 0.995) {
            ++end;
          }
          screen.blend_pixels(Rectangle { area.x + x, area.y + row, end - x, 1 }, color, 1.0);
          x = end;
        } else {
          screen.blend_pixels(Rectangle { area.x + x, area.y + row, 1, 1 }, color, double(value));
          ++x;
        }
      }
    }
  }
};

}

SixelGraphics::SixelGraphics(SixelScreen &screen) :
    SixelGraphics(screen, { 0, 0, screen.get_width(), screen.get_height() }, 0, 0) {
}

SixelGraphics::SixelGraphics(SixelScreen &screen, const Rectangle &clip_rect, int dx, int dy) :
    screen(screen), dx(dx), dy(dy), clip(clip_rect),
    font(laf::LookAndFeel::get<Font>("Font", Font { })) {
}

std::optional<Color> SixelGraphics::get_fill_color() const {
  return this->background_color ? this->background_color : this->foreground_color;
}

std::optional<Color> SixelGraphics::get_line_color() const {
  return this->foreground_color ? this->foreground_color : this->background_color;
}

// Returns the pixel rectangle (offset by dx/dy) clipped to the clip rect.
Rectangle SixelGraphics::clipped(int x, int y, int width, int height) const {
  return Rectangle { x + this->dx, y + this->dy, width, height } & this->clip;
}

void SixelGraphics::draw_pixel_rect(int x, int y, int width, int height) {
  if (auto rect = clipped(x, y, width, height); not rect.empty()) {
    if (auto color = get_line_color()) {
      log_graphics_ln("SixelGraphics::draw_pixel_rect (" << rect.x << ", " << rect.y << " " << rect.width << 'x' << rect.height << ") color=" << color_hex(*color));
      this->screen.fill_pixels(rect, *color);
    }
  }
}

int SixelGraphics::stroke_width() const {
  switch (this->stroke) {
  case Stroke::LIGHT:
  case Stroke::DASHED:
    return 1;
  case Stroke::HEAVY:
  case Stroke::BOLD:
    return 2;
  case Stroke::DOUBLE:
    return 1;
  }
  return 1;
}

void SixelGraphics::clip_rect(int x, int y, int width, int height) {
  this->clip = Rectangle { x + this->dx, y + this->dy, width, height } & this->clip;
}

std::unique_ptr<Graphics> SixelGraphics::create() {
  return std::make_unique<SixelGraphics>(this->screen, this->clip, this->dx, this->dy);
}

std::unique_ptr<Graphics> SixelGraphics::create(int x, int y, int width, int height) {
  auto g = create();
  g->translate(x, y);
  g->clip_rect(0, 0, width, height);
  return g;
}

void SixelGraphics::draw_char(const Char &c, int x, int y, std::optional<Attributes> const &attributes) {
  log_graphics_ln("SixelGraphics::draw_char U+" << std::hex << std::uppercase << uint32_t(c.get_code()) << std::nouppercase << std::dec << " at (" << x << ", " << y << ")");
  blit_glyph(c.get_code(), x, y, attributes);
}

void SixelGraphics::draw_image(Image const &image, int x, int y, int width, int height) {
  if (width <= 0 or height <= 0) {
    return;
  }
  log_graphics_ln("SixelGraphics::draw_image (" << x + this->dx << ", " << y + this->dy << " " << width << 'x' << height << ")");
  this->screen.blit_image(image, Rectangle { x + this->dx, y + this->dy, width, height }, this->clip);
}

void SixelGraphics::blit_glyph(char32_t code, int x, int y, std::optional<Attributes> const &attributes) {
  auto width = std::max(this->font.get_size(), 1);
  auto height = 2 * width;
  auto px = x + this->dx;
  auto py = y + this->dy;

  if (not this->clip.intersects(px, py, width, height)) {
    return;
  }

  // INVERSE swaps the cell's colors, as the text screen's terminal does: the
  // cell fills with the foreground and the glyph is drawn in the background
  // (the block caret). A background fills the whole cell otherwise, as a
  // drawn cell on the text screen does.
  auto inverse = attributes and (*attributes & (Attribute::INVERSE | Attribute::STANDOUT));
  auto background = inverse ? this->foreground_color.value_or(WHITE_COLOR) : this->background_color;
  if (background) {
    this->screen.fill_pixels(Rectangle { px, py, width, height } & this->clip, *background);
  }
  auto foreground = inverse ? this->background_color.value_or(BLACK_COLOR) : this->foreground_color.value_or(WHITE_COLOR);
  auto style = this->font.get_style();
  if (attributes) {
    if (*attributes & Attribute::BOLD) {
      style |= Font::BOLD;
    }
    if (*attributes & Attribute::ITALIC) {
      style |= Font::ITALIC;
    }
  }
  log_graphics_ln("SixelGraphics::blit_glyph U+" << std::hex << std::uppercase << uint32_t(code) << std::nouppercase << std::dec << " at (" << px << ", " << py << " " << width << 'x' << height << ") fg=" << color_hex(foreground));
  this->screen.blit_glyph(px, py, this->screen.get_glyph_font().get(code, width, style), foreground, this->clip);

  // UNDERLINE is one rule along the cell's bottom edge, in the glyph's color;
  // DOUBLE_UNDERLINE paints two rules with a one-pixel gap between them. Both
  // sit under the whole cell, so a larger heading's rule follows its line box.
  if (attributes and (*attributes & Attribute::DOUBLE_UNDERLINE)) {
    this->screen.fill_pixels(Rectangle { px, py + height - 1, width, 1 } & this->clip, foreground);
    if (height > 2) {
      this->screen.fill_pixels(Rectangle { px, py + height - 3, width, 1 } & this->clip, foreground);
    }
  } else if (attributes and (*attributes & Attribute::UNDERLINE)) {
    this->screen.fill_pixels(Rectangle { px, py + height - 1, width, 1 } & this->clip, foreground);
  }

  // CROSSED_OUT is a rule through the cell's middle, in the glyph's color.
  if (attributes and (*attributes & Attribute::CROSSED_OUT)) {
    this->screen.fill_pixels(Rectangle { px, py + height / 2, width, 1 } & this->clip, foreground);
  }
}

void SixelGraphics::draw_hline(int x, int y, int length, std::optional<Attributes> const &attributes) {
  log_graphics_ln("SixelGraphics::draw_hline at (" << x << ", " << y << ") length " << length);
  if (this->stroke == Stroke::DOUBLE) {
    draw_pixel_rect(x, y - 1, length, 1);
    draw_pixel_rect(x, y + 1, length, 1);
  } else {
    auto line_w = stroke_width();
    draw_pixel_rect(x, y - line_w / 2, length, line_w);
  }
}

void SixelGraphics::draw_vline(int x, int y, int length, std::optional<Attributes> const &attributes) {
  log_graphics_ln("SixelGraphics::draw_vline at (" << x << ", " << y << ") length " << length);
  if (this->stroke == Stroke::DOUBLE) {
    draw_pixel_rect(x - 1, y, 1, length);
    draw_pixel_rect(x + 1, y, 1, length);
  } else {
    auto line_w = stroke_width();
    draw_pixel_rect(x - line_w / 2, y, line_w, length);
  }
}

void SixelGraphics::draw_rect(int x, int y, int width, int height) {
  if (width <= 0 or height <= 0) {
    return;
  }
  if (auto color = get_line_color()) {
    // The stroke follows the edges of the rect that was asked for (offset by
    // the graphics translation), with every edge band clipped to the current
    // clip. Stroking the border of the *clipped* rect instead -- as drawing
    // bands around the intersection would -- traces the clip's own perimeter
    // whenever a rect only partially covers the damaged region: a repaint of
    // a menu item would repaint the frame border that crosses it as a cyan
    // frame around the item.
    auto left = x + this->dx;
    auto top = y + this->dy;
    auto right = left + width;
    auto bottom = top + height;
    auto line_w = std::min(stroke_width(), std::min(width, height));

    log_graphics_ln("SixelGraphics::draw_rect (" << left << ", " << top << " " << width << 'x' << height << ") color=" << color_hex(*color));

    this->screen.fill_pixels(Rectangle { left, top, width, line_w } & this->clip, *color); // top
    this->screen.fill_pixels(Rectangle { left, bottom - line_w, width, line_w } & this->clip, *color); // bottom
    this->screen.fill_pixels(Rectangle { left, top, line_w, height } & this->clip, *color); // left
    this->screen.fill_pixels(Rectangle { right - line_w, top, line_w, height } & this->clip, *color); // right

    if (this->stroke == Stroke::DOUBLE) {
      auto inset = 2;
      if (width > 2 * inset + 2 and height > 2 * inset + 2) {
        this->screen.fill_pixels(Rectangle { left + inset, top + inset, width - 2 * inset, 1 } & this->clip, *color);
        this->screen.fill_pixels(Rectangle { left + inset, bottom - inset - 1, width - 2 * inset, 1 } & this->clip, *color);
        this->screen.fill_pixels(Rectangle { left + inset, top + inset, 1, height - 2 * inset } & this->clip, *color);
        this->screen.fill_pixels(Rectangle { right - inset - 1, top + inset, 1, height - 2 * inset } & this->clip, *color);
      }
    }
  }
}

void SixelGraphics::draw_rounded_rect(int x, int y, int width, int height) {
  if (width <= 0 or height <= 0) {
    return;
  }
  if (auto color = get_line_color()) {
    auto const left = x + this->dx;
    auto const top = y + this->dy;
    log_graphics_ln("SixelGraphics::draw_rounded_rect (" << left << ", " << top << " " << width << 'x' << height << ") color=" << color_hex(*color));
    // Cell coordinates put the box's boundary on the first pixel's edge; the
    // coverage grid samples pixel centres, so shift the geometric box half a
    // pixel to keep the same pixels lit while the arcs anti-alias.
    auto const box_left = double(left) - 0.5;
    auto const box_top = double(top) - 0.5;
    auto const radius_of = [&](int w, int h) {
      return double(std::min({ std::max(this->font.get_size() / 2, 2), w / 2, h / 2 }));
    };
    auto coverage = Coverage(this->clip, box_left - 1.0, box_top - 1.0, box_left + width + 1.0, box_top + height + 1.0);
    auto const line_w = double(std::min(stroke_width(), std::min(width, height)));
    coverage.add_rounded_rect_stroke(box_left, box_top, width, height, radius_of(width, height), line_w);
    if (this->stroke == Stroke::DOUBLE and width > 4 and height > 4) {
      coverage.add_rounded_rect_stroke(box_left + 2.0, box_top + 2.0, width - 4, height - 4, radius_of(width - 4, height - 4),
                                       1.0);
    }
    coverage.apply(this->screen, *color);
  }
}

void SixelGraphics::fill_rounded_rect(int x, int y, int width, int height) {
  if (width <= 0 or height <= 0) {
    return;
  }
  if (auto color = get_fill_color()) {
    auto const left = x + this->dx;
    auto const top = y + this->dy;
    log_graphics_ln("SixelGraphics::fill_rounded_rect (" << left << ", " << top << " " << width << 'x' << height << ") color=" << color_hex(*color));
    auto const box_left = double(left) - 0.5;
    auto const box_top = double(top) - 0.5;
    auto const radius = double(std::min({ std::max(this->font.get_size() / 2, 2), width / 2, height / 2 }));
    auto coverage = Coverage(this->clip, box_left - 1.0, box_top - 1.0, box_left + width + 1.0, box_top + height + 1.0);
    coverage.add_rounded_rect(box_left, box_top, width, height, radius);
    coverage.apply(this->screen, *color);
  }
}

void SixelGraphics::draw_polyline(std::span<PointF const> points, bool closed) {
  auto const color = get_line_color();
  if (not color or points.size() < 2) {
    return;
  }
  log_graphics_ln("SixelGraphics::draw_polyline " << points.size() << " points closed=" << closed << " color=" << color_hex(*color));
  auto path = std::vector<PointF> { };
  path.reserve(points.size());
  for (auto const &point : points) {
    path.push_back({ point.x + this->dx, point.y + this->dy });
  }
  auto min_x = path.front().x;
  auto max_x = path.front().x;
  auto min_y = path.front().y;
  auto max_y = path.front().y;
  for (auto const &point : path) {
    min_x = std::min(min_x, point.x);
    max_x = std::max(max_x, point.x);
    min_y = std::min(min_y, point.y);
    max_y = std::max(max_y, point.y);
  }
  auto const double_line = this->stroke == Stroke::DOUBLE and not closed;
  auto const width = double(stroke_width());
  auto const pad = (double_line ? 2.0 : width / 2.0) + 2.0;
  auto coverage = Coverage(this->clip, min_x - pad, min_y - pad, max_x + pad, max_y + pad);
  if (double_line) {
    auto offset_path = [&](double offset) {
      auto offsetted = std::vector<PointF> { };
      offsetted.reserve(path.size());
      for (auto i = std::size_t { 0 }; i < path.size(); ++i) {
        auto const &previous = path[i > 0 ? i - 1 : i];
        auto const &next = path[i + 1 < path.size() ? i + 1 : i];
        auto const dx = next.x - previous.x;
        auto const dy = next.y - previous.y;
        auto const length = std::hypot(dx, dy);
        auto const nx = length > 0.0 ? -dy / length : 0.0;
        auto const ny = length > 0.0 ? dx / length : 0.0;
        offsetted.push_back({ path[i].x + nx * offset, path[i].y + ny * offset });
      }
      return offsetted;
    };
    for (auto offset : { 1.0, -1.0 }) {
      auto offsetted = offset_path(offset);
      coverage.add_polyline(offsetted, false, 1.0);
    }
  } else {
    coverage.add_polyline(path, closed, width);
  }
  coverage.apply(this->screen, *color);
}

void SixelGraphics::draw_ellipse(PointF center, double rx, double ry) {
  auto const color = get_line_color();
  if (not color or rx <= 0.0 or ry <= 0.0) {
    return;
  }
  auto const cx = center.x + this->dx;
  auto const cy = center.y + this->dy;
  log_graphics_ln("SixelGraphics::draw_ellipse (" << cx << ", " << cy << ") radii " << rx << 'x' << ry << " color=" << color_hex(*color));
  auto const width = double(stroke_width());
  auto const pad = width / 2.0 + 2.0;
  auto coverage = Coverage(this->clip, cx - rx - pad, cy - ry - pad, cx + rx + pad, cy + ry + pad);
  coverage.add_ellipse(cx, cy, rx, ry, width);
  coverage.apply(this->screen, *color);
}

void SixelGraphics::fill_triangle(PointF a, PointF b, PointF c) {
  auto const color = get_fill_color();
  if (not color) {
    return;
  }
  log_graphics_ln("SixelGraphics::fill_triangle (" << a.x << ", " << a.y << "), (" << b.x << ", " << b.y << "), (" << c.x << ", " << c.y << ") color=" << color_hex(*color));
  auto const translated_a = PointF { a.x + this->dx, a.y + this->dy };
  auto const translated_b = PointF { b.x + this->dx, b.y + this->dy };
  auto const translated_c = PointF { c.x + this->dx, c.y + this->dy };
  auto const min_x = std::min({ translated_a.x, translated_b.x, translated_c.x }) - 2.0;
  auto const max_x = std::max({ translated_a.x, translated_b.x, translated_c.x }) + 2.0;
  auto const min_y = std::min({ translated_a.y, translated_b.y, translated_c.y }) - 2.0;
  auto const max_y = std::max({ translated_a.y, translated_b.y, translated_c.y }) + 2.0;
  auto coverage = Coverage(this->clip, min_x, min_y, max_x, max_y);
  coverage.add_triangle(translated_a, translated_b, translated_c);
  coverage.apply(this->screen, *color);
}

void SixelGraphics::fill_ellipse(PointF center, double rx, double ry) {
  auto const color = get_fill_color();
  if (not color or rx <= 0.0 or ry <= 0.0) {
    return;
  }
  auto const cx = center.x + this->dx;
  auto const cy = center.y + this->dy;
  log_graphics_ln("SixelGraphics::fill_ellipse (" << cx << ", " << cy << ") radii " << rx << 'x' << ry << " color=" << color_hex(*color));
  auto coverage = Coverage(this->clip, cx - rx - 2.0, cy - ry - 2.0, cx + rx + 2.0, cy + ry + 2.0);
  coverage.add_fill_ellipse(cx, cy, rx, ry);
  coverage.apply(this->screen, *color);
}

void SixelGraphics::fill_polygon(std::span<PointF const> points) {
  auto const color = get_fill_color();
  if (not color or points.size() < 3) {
    return;
  }
  log_graphics_ln("SixelGraphics::fill_polygon " << points.size() << " points color=" << color_hex(*color));
  auto path = std::vector<PointF> { };
  path.reserve(points.size());
  auto min_x = points.front().x + this->dx;
  auto max_x = min_x;
  auto min_y = points.front().y + this->dy;
  auto max_y = min_y;
  for (auto const &point : points) {
    auto const translated = PointF { point.x + this->dx, point.y + this->dy };
    min_x = std::min(min_x, translated.x);
    max_x = std::max(max_x, translated.x);
    min_y = std::min(min_y, translated.y);
    max_y = std::max(max_y, translated.y);
    path.push_back(translated);
  }
  auto coverage = Coverage(this->clip, min_x - 2.0, min_y - 2.0, max_x + 2.0, max_y + 2.0);
  coverage.add_fill_polygon(path);
  coverage.apply(this->screen, *color);
}

void SixelGraphics::draw_string(std::string_view str, int x, int y, std::optional<Attributes> const &attributes) {
  log_graphics_ln("SixelGraphics::draw_string \"" << str << "\" at (" << x << ", " << y << ")");
  auto cx = x;
  auto index = std::size_t { 0 };
  while (index < str.size()) {
    auto code = char32_t { };
    auto len = util::mb_to_c32(str.data() + index, str.size() - index, &code);
    if (len <= 0) {
      index += 1;
      continue;
    }
    auto width = util::unicode::glyph_width(code);
    if (width < 0) {
      // A control character is not a glyph: draw the one space the layout
      // measured for it instead of moving the pen backwards.
      code = ' ';
      width = 1;
    }
    draw_char(Char(code), cx, y, attributes);
    cx += width * this->font.get_size();
    index += std::size_t(len);
  }
}

void SixelGraphics::fill_rect(int x, int y, int width, int height) {
  if (auto rect = clipped(x, y, width, height); not rect.empty()) {
    if (auto color = get_fill_color()) {
      log_graphics_ln("SixelGraphics::fill_rect (" << rect.x << ", " << rect.y << " " << rect.width << 'x' << rect.height << ") color=" << color_hex(*color));
      this->screen.fill_pixels(rect, *color);
    }
  }
}

void SixelGraphics::blend_rect(int x, int y, int width, int height, const Color &color, double opacity) {
  if (auto rect = clipped(x, y, width, height); not rect.empty()) {
    log_graphics_ln("SixelGraphics::blend_rect (" << rect.x << ", " << rect.y << " " << rect.width << 'x' << rect.height << ") color=" << color_hex(color) << " opacity=" << opacity);
    this->screen.blend_pixels(rect, color, opacity);
  }
}

void SixelGraphics::push_opacity(int x, int y, int width, int height, double opacity) {
  // An empty rect still pushes an empty group, so the push and pop pair stays
  // balanced when the caller is clipped away.
  this->screen.push_opacity(clipped(x, y, width, height), opacity);
}

void SixelGraphics::pop_opacity() {
  this->screen.pop_opacity();
}

Rectangle SixelGraphics::get_clip_rect() const {
  return { this->clip.x - this->dx, this->clip.y - this->dy, this->clip.width, this->clip.height };
}

void SixelGraphics::set_clip_rect(const Rectangle &rect) {
  this->clip = { rect.x + this->dx, rect.y + this->dy, rect.width, rect.height };
}

bool SixelGraphics::hit_clip_rect(int x, int y, int width, int height) const {
  return this->clip.intersects(x + this->dx, y + this->dy, width, height);
}

std::optional<Color> const& SixelGraphics::get_foreground_color() const {
  return this->foreground_color;
}

void SixelGraphics::set_foreground_color(std::optional<Color> const &color) {
  this->foreground_color = color;
}

std::optional<Color> const& SixelGraphics::get_background_color() const {
  return this->background_color;
}

void SixelGraphics::set_background_color(std::optional<Color> const &color) {
  this->background_color = color;
}

Font SixelGraphics::get_font() const {
  return this->font;
}

void SixelGraphics::set_font(const Font &font) {
  this->font = font;
}

Stroke SixelGraphics::get_stroke() const {
  return this->stroke;
}

void SixelGraphics::set_stroke(Stroke stroke) {
  this->stroke = stroke;
}

void SixelGraphics::translate(int dx, int dy) {
  this->dx += dx;
  this->dy += dy;
}

void SixelGraphics::flush() {
  this->screen.flush();
}

}
