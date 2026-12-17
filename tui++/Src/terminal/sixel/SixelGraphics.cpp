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

namespace tui {

namespace {

// "#RRGGBB", the format the log lines use for colors.
std::string color_hex(Color const &color) {
  char buffer[8];
  std::snprintf(buffer, sizeof buffer, "#%02X%02X%02X", int(color.red()), int(color.green()), int(color.blue()));
  return buffer;
}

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

    auto draw_ring = [&](int ring_left, int ring_top, int ring_width, int ring_height, int line_w) {
      // Half a glyph wide, so the arc reads as a corner and stays inside the
      // padding a bubble leaves around its text.
      auto const radius = std::min({ std::max(this->font.get_size() / 2, 2), ring_width / 2, ring_height / 2 });

      // The straight edges span between the four corner arcs.
      if (ring_width > 2 * radius) {
        this->screen.fill_pixels(Rectangle { ring_left + radius, ring_top, ring_width - 2 * radius, line_w } & this->clip, *color);
        this->screen.fill_pixels(Rectangle { ring_left + radius, ring_top + ring_height - line_w, ring_width - 2 * radius, line_w } & this->clip, *color);
      }
      if (ring_height > 2 * radius) {
        this->screen.fill_pixels(Rectangle { ring_left, ring_top + radius, line_w, ring_height - 2 * radius } & this->clip, *color);
        this->screen.fill_pixels(Rectangle { ring_left + ring_width - line_w, ring_top + radius, line_w, ring_height - 2 * radius } & this->clip, *color);
      }

      // One quarter ring per corner: a pixel belongs to the arc when its centre
      // lies between the arc's inner and outer radius.
      auto arc = [&](int cx, int cy, int sx, int sy) {
        for (auto dy = 0; dy < radius; ++dy) {
          for (auto dx = 0; dx < radius; ++dx) {
            auto px = cx + (sx < 0 ? -1 - dx : dx);
            auto py = cy + (sy < 0 ? -1 - dy : dy);
            auto ox = double(px) + 0.5 - double(cx);
            auto oy = double(py) + 0.5 - double(cy);
            auto distance = std::sqrt(ox * ox + oy * oy);
            if (distance <= double(radius) and distance >= double(std::max(0, radius - line_w))) {
              this->screen.fill_pixels(Rectangle { px, py, 1, 1 } & this->clip, *color);
            }
          }
        }
      };
      arc(ring_left + radius, ring_top + radius, -1, -1);
      arc(ring_left + ring_width - radius, ring_top + radius, 1, -1);
      arc(ring_left + radius, ring_top + ring_height - radius, -1, 1);
      arc(ring_left + ring_width - radius, ring_top + ring_height - radius, 1, 1);
    };

    auto const line_w = std::min(stroke_width(), std::min(width, height));
    draw_ring(left, top, width, height, line_w);
    if (this->stroke == Stroke::DOUBLE and width > 4 and height > 4) {
      draw_ring(left + 2, top + 2, width - 4, height - 4, 1);
    }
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
    auto const radius = std::min({ std::max(this->font.get_size() / 2, 2), width / 2, height / 2 });
    auto fill = [&](int fx, int fy, int fw, int fh) {
      if (fw > 0 and fh > 0) {
        this->screen.fill_pixels(Rectangle { fx, fy, fw, fh } & this->clip, *color);
      }
    };
    fill(left + radius, top, width - 2 * radius, height);
    fill(left, top + radius, width, height - 2 * radius);
    auto disc = [&](int cx, int cy, int sx, int sy) {
      for (auto dy = 0; dy < radius; ++dy) {
        for (auto dx = 0; dx < radius; ++dx) {
          auto px = cx + (sx < 0 ? -1 - dx : dx);
          auto py = cy + (sy < 0 ? -1 - dy : dy);
          auto ox = double(px) + 0.5 - double(cx);
          auto oy = double(py) + 0.5 - double(cy);
          if (ox * ox + oy * oy <= double(radius) * double(radius)) {
            this->screen.fill_pixels(Rectangle { px, py, 1, 1 } & this->clip, *color);
          }
        }
      }
    };
    disc(left + radius, top + radius, -1, -1);
    disc(left + width - radius, top + radius, 1, -1);
    disc(left + radius, top + height - radius, -1, 1);
    disc(left + width - radius, top + height - radius, 1, 1);
  }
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
