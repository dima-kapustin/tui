#include <tui++/Symbols.h>
#include <tui++/CharIterator.h>
#include <tui++/TextMetrics.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/env.h>

#include <tui++/terminal/text/TextScreen.h>
#include <tui++/terminal/text/TextGraphics.h>
#include <tui++/terminal/text/TextImageEncoder.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

namespace {

// The full Block Elements set is opt-in: the default safe set is the one a
// theme or a font can rely on. TUI_IMAGE_GLYPHS overrides the theme for one
// run, like the other TUI_* diagnostics.
bool full_image_glyphs() {
  if (auto env = util::get_env("TUI_IMAGE_GLYPHS")) {
    return *env == "FULL" or *env == "full";
  }
  auto const value = laf::LookAndFeel::get<std::string>("TextImage.Glyphs", "SAFE");
  return value == "FULL" or value == "full";
}

}

TextGraphics::BoxCharacters TextGraphics::LIGHT_BOX = //
    { .top_left = Symbols::DOWN_AND_RIGHT_LIGHT, //
      .top = Symbols::HORIZONTAL_LIGHT, //
      .top_right = Symbols::DOWN_AND_LEFT_LIGHT, //
      .right = Symbols::VERTICAL_LIGHT, //
      .bottom_right = Symbols::UP_AND_LEFT_LIGHT, //
      .bottom = Symbols::HORIZONTAL_LIGHT, //
      .bottom_left = Symbols::UP_AND_RIGHT_LIGHT, //
      .left = Symbols::VERTICAL_LIGHT, //
      .horizontal = Symbols::HORIZONTAL_LIGHT, //
      .vertical = Symbols::VERTICAL_LIGHT };

TextGraphics::BoxCharacters TextGraphics::HEAVY_BOX = //
    { .top_left = Symbols::DOWN_AND_RIGHT_HEAVY, //
      .top = Symbols::HORIZONTAL_HEAVY, //
      .top_right = Symbols::DOWN_AND_LEFT_HEAVY, //
      .right = Symbols::VERTICAL_HEAVY, //
      .bottom_right = Symbols::UP_AND_LEFT_HEAVY, //
      .bottom = Symbols::HORIZONTAL_HEAVY, //
      .bottom_left = Symbols::UP_AND_RIGHT_HEAVY, //
      .left = Symbols::VERTICAL_HEAVY, //
      .horizontal = Symbols::HORIZONTAL_HEAVY, //
      .vertical = Symbols::VERTICAL_HEAVY };

TextGraphics::BoxCharacters TextGraphics::DOUBLE_BOX = //
    { .top_left = Symbols::DOWN_AND_RIGHT_DOUBLE, //
      .top = Symbols::HORIZONTAL_DOUBLE, //
      .top_right = Symbols::DOWN_AND_LEFT_DOUBLE, //
      .right = Symbols::VERTICAL_DOUBLE, //
      .bottom_right = Symbols::UP_AND_LEFT_DOUBLE, //
      .bottom = Symbols::HORIZONTAL_DOUBLE, //
      .bottom_left = Symbols::UP_AND_RIGHT_DOUBLE, //
      .left = Symbols::VERTICAL_DOUBLE, //
      .horizontal = Symbols::HORIZONTAL_DOUBLE, //
      .vertical = Symbols::VERTICAL_DOUBLE };

TextGraphics::BoxCharacters TextGraphics::ROUNDED_LIGHT_BOX = //
    { .top_left = Symbols::DOWN_AND_RIGHT_ARC, //
      .top = Symbols::HORIZONTAL_LIGHT, //
      .top_right = Symbols::DOWN_AND_LEFT_ARC, //
      .right = Symbols::VERTICAL_LIGHT, //
      .bottom_right = Symbols::UP_AND_LEFT_ARC, //
      .bottom = Symbols::HORIZONTAL_LIGHT, //
      .bottom_left = Symbols::UP_AND_RIGHT_ARC, //
      .left = Symbols::VERTICAL_LIGHT, //
      .horizontal = Symbols::HORIZONTAL_LIGHT, //
      .vertical = Symbols::VERTICAL_LIGHT };

constexpr std::optional<Attributes> operator|(std::optional<Attributes> const &x, std::optional<Attributes> const &y) {
  return x ? (y ? (x.value() | y.value()) : x) : std::nullopt;
}

TextGraphics::TextGraphics(TextScreen &screen) :
    TextGraphics(screen, { 0, 0, screen.get_width(), screen.get_height() }, 0, 0) {
}

TextGraphics::TextGraphics(TextScreen &screen, const Rectangle &clip_rect, int dx, int dy) :
    screen(screen) {
  // The colors, the font (and with it the attribute bits) and the clip are
  // all default-constructed empty/optional; reset() gives them their neutral
  // state, so a draw that does not set them behaves like a plain one (an
  // empty attribute set must never swallow the attributes a draw passes
  // explicitly, e.g. the caret's INVERSE or UNDERLINE).
  reset(clip_rect);
  this->dx = dx;
  this->dy = dy;
}

const TextGraphics::BoxCharacters& TextGraphics::get_box_chars(Stroke stroke) {
  switch (stroke) {
  default:
  case Stroke::LIGHT:
    return LIGHT_BOX;
  case Stroke::HEAVY:
    return HEAVY_BOX;
  case Stroke::DOUBLE:
    return DOUBLE_BOX;
  }
}

void TextGraphics::draw_rect(int x, int y, int width, int height, const BoxCharacters &chars) {
  int left = x + this->dx, top = y + this->dy;
  int right = left + width, bottom = top + height;
  int clip_left = this->clip.x;
  int clip_top = this->clip.y;
  int clip_right = clip_left + this->clip.width;
  int clip_bottom = clip_top + this->clip.height;

  int max_left = std::max(left, clip_left);
  int min_right = std::min(right, clip_right);
  int max_top = std::max(top, clip_top);
  int min_bottom = std::min(bottom, clip_bottom);

  // Each edge is drawn across the span the clip leaves of it: the corner
  // glyphs where the box's own corners are inside the clip, the plain edge
  // glyph for every other cell -- the cell at the clip's edge included. The
  // runs used to start one cell in, holding back the cell where the box's own
  // corner would be; when the clip cuts the box that corner belongs to
  // another region, so the cell was left unpainted: a repaint of part of a
  // border showed as a gap (the black square a closed dropdown left on the
  // frame's border).
  if (top >= clip_top and top < clip_bottom and max_left < min_right) {
    for (int i = max_left; i < min_right; ++i) {
      this->screen.draw_char(i == left ? chars.top_left : (i == right - 1 ? chars.top_right : chars.top), i, top, this->foreground_color, this->background_color, this->attributes);
    }
  }

  // If the bottom of the box is outside the clipping rectangle, don't bother
  if (bottom > clip_top and bottom <= clip_bottom and max_left < min_right) {
    for (int i = max_left; i < min_right; ++i) {
      this->screen.draw_char(i == left ? chars.bottom_left : (i == right - 1 ? chars.bottom_right : chars.bottom), i, bottom - 1, this->foreground_color, this->background_color, this->attributes);
    }
  }

  // If the left side of the box is outside the clipping rectangle, don't bother.
  if (left >= clip_left and left < clip_right) {
    for (int i = max_top; i < min_bottom; ++i) {
      if (i == top or i == bottom - 1) {
        continue; // the corners are the horizontal edges' to draw
      }
      this->screen.draw_char(chars.left, left, i, this->foreground_color, this->background_color, this->attributes);
    }
  }
  //
  // If the right side of the box is outside the clipping rectangle, don't bother.
  if (right > clip_left and right <= clip_right) {
    for (int i = max_top; i < min_bottom; ++i) {
      if (i == top or i == bottom - 1) {
        continue; // the corners are the horizontal edges' to draw
      }
      this->screen.draw_char(chars.right, right - 1, i, this->foreground_color, this->background_color, this->attributes);
    }
  }
}

void TextGraphics::clip_rect(int x, int y, int width, int height) {
  int left = x + this->dx;
  int top = y + this->dy;
  int right = left + width;
  int bottom = top + height;

  // The intersection with the current clip. Each edge is clipped against
  // the CURRENT clip's edge: taking the clip's size from the already-
  // maxed-out opposite edge (e.g. bottom = clip_top + clip.height) would
  // extend the clip past its real bottom when the new rect starts inside
  // it, letting paint escape the screen for components that straddle the
  // edge (a popup whose bottom row is below the screen).
  int clip_left = std::max(this->clip.x, left);
  int clip_right = std::min(this->clip.x + this->clip.width, right);
  int clip_top = std::max(this->clip.y, top);
  int clip_bottom = std::min(this->clip.y + this->clip.height, bottom);

  int clip_width = clip_right - clip_left;
  int clip_height = clip_bottom - clip_top;

  this->clip.set(clip_left, clip_top, clip_width, clip_height);
}

std::unique_ptr<Graphics> TextGraphics::create() {
  return std::make_unique<TextGraphics>(this->screen, this->clip, this->dx, this->dy);
}

std::unique_ptr<Graphics> TextGraphics::create(int x, int y, int width, int height) {
  auto g = create();
  g->translate(x, y);
  g->clip_rect(0, 0, width, height);
  return g;
}

void TextGraphics::draw_char(const Char &c, int x, int y, std::optional<Attributes> const &attributes) {
  if (this->clip.contains(x + this->dx, y + this->dy)) {
    this->screen.draw_char(c, x + this->dx, y + this->dy, this->foreground_color, this->background_color, this->attributes | attributes, this->hyperlink);
  }
}

void TextGraphics::draw_image(Image const &image, int x, int y, int width, int height) {
  if (width <= 0 or height <= 0) {
    return;
  }
  auto const glyph_set = full_image_glyphs() ? GlyphSet::FULL : GlyphSet::SAFE;
  auto const cells = TextImageEncoder::encode(image, { x + this->dx, y + this->dy, width, height }, this->clip, this->background_color, glyph_set);
  for (auto const &cell : cells) {
    this->screen.draw_char(cell.glyph, cell.x, cell.y, cell.foreground, cell.background, this->attributes, this->hyperlink);
  }
}

void TextGraphics::draw_hline(int x, int y, int length, std::optional<Attributes> const &attributes) {
  if (auto const rect = this->clip.intersection(x + this->dx, y + this->dy, length, 1)) {
    auto &chars = get_box_chars(this->stroke);
    for (int x = rect.left(), right = rect.right(); x < right; ++x) {
      this->screen.draw_char(chars.horizontal, x, rect.y, this->foreground_color, this->background_color, this->attributes | attributes);
    }
  }
}

void TextGraphics::draw_rect(int x, int y, int width, int height) {
  draw_rect(x, y, width, height, get_box_chars(this->stroke));
}

void TextGraphics::draw_rounded_rect(int x, int y, int width, int height) {
  auto chars = get_box_chars(this->stroke);
  // Unicode has only the light arc corners; the straight runs keep the requested stroke.
  chars.top_left = ROUNDED_LIGHT_BOX.top_left;
  chars.top_right = ROUNDED_LIGHT_BOX.top_right;
  chars.bottom_right = ROUNDED_LIGHT_BOX.bottom_right;
  chars.bottom_left = ROUNDED_LIGHT_BOX.bottom_left;
  draw_rect(x, y, width, height, chars);
}

void TextGraphics::draw_polyline(std::span<PointF const> points, bool closed) {
  auto const color = this->foreground_color ? this->foreground_color : this->background_color;
  if (not color or points.empty()) {
    return;
  }
  auto plot = [&](double x, double y) {
    auto const cx = int(std::floor(x)) + this->dx;
    auto const cy = int(std::floor(y)) + this->dy;
    if (this->clip.contains(cx, cy)) {
      this->screen.draw_char(' ', cx, cy, *color, *color, this->attributes, this->hyperlink);
    }
  };
  auto segment = [&](PointF const &a, PointF const &b) {
    auto const steps = std::max(1, int(std::ceil(std::max(std::abs(b.x - a.x), std::abs(b.y - a.y)))));
    for (int i = 0; i <= steps; ++i) {
      auto const t = double(i) / double(steps);
      plot(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
    }
  };
  for (auto i = std::size_t { 0 }; i + 1 < points.size(); ++i) {
    segment(points[i], points[i + 1]);
  }
  if (closed and points.size() > 2) {
    segment(points.back(), points.front());
  }
}

void TextGraphics::draw_ellipse(PointF center, double rx, double ry) {
  if (rx <= 0.0 or ry <= 0.0) {
    return;
  }
  auto const steps = std::max(12, int(std::ceil(2.0 * std::numbers::pi * std::max(rx, ry) * 1.5)));
  auto points = std::vector<PointF> { };
  points.reserve(std::size_t(steps));
  for (auto step = 0; step < steps; ++step) {
    auto const angle = 2.0 * std::numbers::pi * double(step) / double(steps);
    points.push_back({ center.x + rx * std::cos(angle), center.y + ry * std::sin(angle) });
  }
  draw_polyline(points, true);
}

void TextGraphics::fill_triangle(PointF a, PointF b, PointF c) {
  auto const points = std::array<PointF, 3> { a, b, c };
  fill_polygon(points);
}

void TextGraphics::fill_ellipse(PointF center, double rx, double ry) {
  auto const color = this->background_color ? this->background_color : this->foreground_color;
  if (not color or rx <= 0.0 or ry <= 0.0) {
    return;
  }
  auto fill_cell = [&](int x, int y) {
    auto const cx = x + this->dx;
    auto const cy = y + this->dy;
    if (this->clip.contains(cx, cy)) {
      this->screen.draw_char(' ', cx, cy, *color, *color, this->attributes, this->hyperlink);
    }
  };
  for (auto y = int(std::floor(center.y - ry)); y <= int(std::ceil(center.y + ry)); ++y) {
    auto const v = (double(y) + 0.5 - center.y) / ry;
    if (std::abs(v) >= 1.0) {
      continue;
    }
    auto const half = rx * std::sqrt(1.0 - v * v);
    auto const left = int(std::ceil(center.x - half - 0.5));
    auto const right = int(std::floor(center.x + half - 0.5));
    for (auto x = left; x <= right; ++x) {
      fill_cell(x, y);
    }
  }
}

void TextGraphics::fill_polygon(std::span<PointF const> points) {
  auto const color = this->background_color ? this->background_color : this->foreground_color;
  if (not color or points.size() < 3) {
    return;
  }
  auto fill_cell = [&](int x, int y) {
    auto const cx = x + this->dx;
    auto const cy = y + this->dy;
    if (this->clip.contains(cx, cy)) {
      this->screen.draw_char(' ', cx, cy, *color, *color, this->attributes, this->hyperlink);
    }
  };
  auto min_y = points.front().y;
  auto max_y = points.front().y;
  for (auto const &point : points) {
    min_y = std::min(min_y, point.y);
    max_y = std::max(max_y, point.y);
  }
  for (auto y = int(std::floor(min_y)); y <= int(std::ceil(max_y)); ++y) {
    auto const py = double(y) + 0.5;
    auto crossings = std::vector<double> { };
    for (auto i = std::size_t { 0 }, j = points.size() - 1; i < points.size(); j = i++) {
      auto const &a = points[j];
      auto const &b = points[i];
      if ((a.y <= py) != (b.y <= py)) {
        crossings.push_back(a.x + (b.x - a.x) * (py - a.y) / (b.y - a.y));
      }
    }
    std::sort(crossings.begin(), crossings.end());
    for (auto k = std::size_t { 0 }; k + 1 < crossings.size(); k += 2) {
      auto const left = int(std::ceil(crossings[k] - 0.5));
      auto const right = int(std::ceil(crossings[k + 1] - 0.5));
      for (auto x = left; x < right; ++x) {
        fill_cell(x, y);
      }
    }
  }
}

void TextGraphics::draw_string(std::string_view str, int x, int y, std::optional<Attributes> const &attributes) {
  x += this->dx;
  y += this->dy;
  auto metrics = this->screen.get_text_metrics();
  if (auto const rect = this->clip.intersection(x, y, metrics->get_width(str), 1)) {
    auto const left = rect.left(), right = rect.right();
    for (auto &&ch : to_chars(str)) {
      auto glyph_width = metrics->get_char_width(ch.get_code());
      if ((x + glyph_width) >= left) {
        this->screen.draw_char(ch, x, y, this->foreground_color, this->background_color, this->attributes | attributes, this->hyperlink);
      }
      x += glyph_width;
      if (x >= right) {
        break;
      }
    }
  }
}

void TextGraphics::draw_vline(int x, int y, int length, std::optional<Attributes> const &attributes) {
  if (auto const rect = this->clip.intersection(x + this->dx, y + this->dy, 1, length)) {
    auto &chars = get_box_chars(this->stroke);
    for (auto y = rect.top(), bottom = rect.bottom(); y < bottom; ++y) {
      this->screen.draw_char(chars.vertical, rect.x, y, this->foreground_color, this->background_color, this->attributes | attributes);
    }
  }
}

void TextGraphics::fill_rect(int x, int y, int width, int height) {
  if (auto const rect = this->clip.intersection(x + this->dx, y + this->dy, width, height)) {
    for (auto j = rect.top(), bottom = rect.bottom(); j < bottom; j++) {
      for (auto i = rect.left(), right = rect.right(); i < right; i++) {
        this->screen.draw_char(' ', i, j, this->foreground_color, this->background_color, this->attributes);
      }
    }
  }
}

void TextGraphics::blend_rect(int x, int y, int width, int height, const Color &color, double opacity) {
  if (auto const rect = this->clip.intersection(x + this->dx, y + this->dy, width, height)) {
    this->screen.blend_rect(rect, color, opacity);
  }
}

void TextGraphics::push_opacity(int x, int y, int width, int height, double opacity) {
  // An empty intersection still pushes an empty group, so every
  // push_opacity() stays paired with a pop_opacity().
  auto const rect = this->clip.intersection(x + this->dx, y + this->dy, width, height);
  this->screen.push_opacity(rect, opacity);
}

void TextGraphics::pop_opacity() {
  this->screen.pop_opacity();
}

Rectangle TextGraphics::get_clip_rect() const {
  auto clip_rect = this->clip;
  clip_rect.translate(-this->dx, -this->dy);
  return clip_rect;
}

std::optional<Color> const& TextGraphics::get_foreground_color() const {
  return this->foreground_color;
}

std::optional<Color> const& TextGraphics::get_background_color() const {
  return this->background_color;
}

void TextGraphics::set_foreground_color(std::optional<Color> const &color) {
  this->foreground_color = color;
}

void TextGraphics::set_background_color(std::optional<Color> const &color) {
  this->background_color = color;
}

Font TextGraphics::get_font() const {
  return this->font;
}

void TextGraphics::set_hyperlink(std::shared_ptr<Hyperlink const> const &link) {
  this->hyperlink = link;
}

std::shared_ptr<Hyperlink const> TextGraphics::get_hyperlink() const {
  return this->hyperlink;
}

void TextGraphics::reset(const Rectangle &clip) {
  this->foreground_color = { };
  this->background_color = { };
  this->font = { };
  this->attributes = Attributes::NONE;
  this->hyperlink = { };
  this->clip = clip;
  this->dx = this->dy = 0;
}

void TextGraphics::set_clip_rect(const Rectangle &rect) {
  this->clip = rect;
  this->clip.translate(this->dx, this->dy);
}

bool TextGraphics::hit_clip_rect(int x, int y, int width, int height) const {
  auto clip_rect = get_clip_rect();
  return clip_rect.intersects(x, y, width, height);
}

void TextGraphics::set_font(const Font &font) {
  this->font = font;
  update_attributes();
}

Stroke TextGraphics::get_stroke() const {
  return this->stroke;
}

void TextGraphics::set_stroke(Stroke stroke) {
  this->stroke = stroke;
}

void TextGraphics::translate(int dx, int dy) {
  this->dx += dx;
  this->dy += dy;
}

void TextGraphics::update_attributes() {
  auto attributes = Attributes::NONE;
  if (this->font.get_style() & Font::BOLD) {
    attributes = Attribute::BOLD;
  }

  if (this->font.get_style() & Font::ITALIC) {
    attributes |= Attribute::ITALIC;
  }

  this->attributes = attributes;
}

void TextGraphics::flush() {
  this->screen.flush();
}

}
