#include <tui++/mermaid/DiagramView.h>

#include <tui++/Attributes.h>
#include <tui++/Char.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/ComponentUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::mermaid {

namespace {

// The cell size in Graphics units: 1x1 on the text backend, the terminal cell
// in pixels on sixel. The delegate multiplies every scene coordinate by it so
// one paint path serves both backends.
struct Scale {
  int cell_width = 1;
  int cell_height = 1;
};

Scale get_scale() {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return { };
  }
  return { std::max(1, metrics->get_char_width('M')), std::max(1, metrics->get_line_height()) };
}

Rectangle scale_rect(Rectangle const &rect, Scale const &s) {
  return { rect.x * s.cell_width, rect.y * s.cell_height, rect.width * s.cell_width, rect.height * s.cell_height };
}

struct Colors {
  Color background { 0, 0, 0 };
  Color foreground { 0, 0, 0 };
  Color box_border { 0, 0, 0 };
  Color line { 0, 0, 0 };
  Color frame_border { 0, 0, 0 };
  Color frame_title_background { 0, 0, 0 };
  Color note_border { 0, 0, 0 };
  Color note_background { 0, 0, 0 };
  Color activation_background { 0, 0, 0 };
  Color activation_border { 0, 0, 0 };
  Color lifeline { 0, 0, 0 };
  Color bar { 0, 0, 0 };
  Color bar_secondary { 0, 0, 0 };
  Color grid { 0, 0, 0 };
  Color axis { 0, 0, 0 };
  Color pie_border { 0, 0, 0 };
  std::array<std::optional<Color>, 8> palette;
};

// The view's face (some by MarkdownView from the document) is the diagram's
// face: boxes and labels inherit it, and only the accent keys come from the
// theme. A stylesheet nests DiagramView under MarkdownView through the view's
// Theme.Scope to restyle one document view's diagrams. A chart scene takes its
// palette indices from the graph-family categorical palette instead.
Colors get_colors(Component const &c, DiagramPalette source) {
  auto const background = c.get_background_color().value_or(Color { 0, 0, 0 });
  auto const foreground = c.get_foreground_color().value_or(Color { 255, 255, 255 });
  auto const color = [&c](std::string_view key, Color const &fallback) {
    return laf::LookAndFeel::get<std::optional<Color>>(&c, key).value_or(fallback);
  };
  auto colors = Colors { };
  colors.background = background;
  colors.foreground = foreground;
  colors.box_border = color("DiagramView.Box.BorderColor", foreground);
  colors.line = color("DiagramView.Line.Color", foreground);
  colors.frame_border = color("DiagramView.Frame.BorderColor", foreground);
  colors.frame_title_background = color("DiagramView.Frame.TitleBackgroundColor", background);
  colors.lifeline = color("DiagramView.Lifeline.Color", foreground);
  colors.note_border = color("DiagramView.Note.BorderColor", foreground);
  colors.note_background = color("DiagramView.Note.BackgroundColor", background);
  colors.activation_background = color("DiagramView.Activation.BackgroundColor", background);
  colors.activation_border = color("DiagramView.Activation.BorderColor", colors.frame_border);
  colors.bar = color("DiagramView.Bar.Color", foreground);
  colors.bar_secondary = color("DiagramView.Bar.SecondaryColor", colors.bar);
  colors.grid = color("DiagramView.Grid.Color", colors.line);
  colors.axis = color("DiagramView.Axis.Color", foreground);
  colors.pie_border = color("DiagramView.Pie.BorderColor", colors.line);
  auto const palette_key = source == DiagramPalette::GRAPH ? std::string_view { "GraphView.PaletteColor" }
                                                          : std::string_view { "DiagramView.PaletteColor" };
  for (auto i = 0; i < int(colors.palette.size()); ++i) {
    colors.palette[std::size_t(i)] = color(std::string(palette_key) + std::to_string(i + 1), foreground);
  }
  return colors;
}

std::vector<std::string_view> text_lines(std::string const &text) {
  auto lines = std::vector<std::string_view> { };
  auto start = std::size_t { 0 };
  while (true) {
    auto const end = text.find('\n', start);
    if (end == std::string::npos) {
      lines.push_back(std::string_view(text).substr(start));
      return lines;
    }
    lines.push_back(std::string_view(text).substr(start, end - start));
    start = end + 1;
  }
}

void draw_box_outline(Graphics &g, DiagramBox const &box, Scale const &s) {
  auto const bounds = scale_rect(box.bounds, s);
  switch (box.shape) {
  case DiagramBoxShape::ROUNDED:
  case DiagramBoxShape::CIRCLE:
  case DiagramBoxShape::STADIUM:
  case DiagramBoxShape::CYLINDER:
    g.draw_rounded_rect(bounds);
    return;
  default:
    break;
  }
  g.draw_rect(bounds);
  if (box.bounds.width < 2 or box.bounds.height < 2) {
    return;
  }
  auto corner = [&](int x, int y, char32_t glyph) {
    g.draw_char(Char { glyph }, x * s.cell_width, y * s.cell_height);
  };
  auto const left = box.bounds.x;
  auto const right = box.bounds.x + box.bounds.width - 1;
  auto const top = box.bounds.y;
  auto const bottom = box.bounds.y + box.bounds.height - 1;
  switch (box.shape) {
  case DiagramBoxShape::DIAMOND:
  case DiagramBoxShape::HEXAGON:
    corner(left, top, U'╱');
    corner(right, top, U'╲');
    corner(left, bottom, U'╲');
    corner(right, bottom, U'╱');
    return;
  case DiagramBoxShape::PARALLELOGRAM:
    corner(left, top, U'╱');
    corner(right, bottom, U'╱');
    return;
  default:
    return;
  }
}

void draw_text_block(Graphics &g, std::string const &text, Rectangle const &area, Color const &foreground, Color const &background,
                     Scale const &s, double font_scale) {
  if (text.empty() or area.width < 1 or area.height < 1) {
    return;
  }
  auto const lines = text_lines(text);
  auto const base_font = g.get_font();
  auto font = base_font;
  if (font_scale != 1.0) {
    font.set_size(std::max(1, int(std::lround(double(base_font.get_size()) * font_scale))));
  }
  auto metrics = screen.get_text_metrics(font);
  auto const line_height = std::max(1, metrics ? metrics->get_line_height() : s.cell_height);
  auto const box = scale_rect(area, s);
  auto const start = box.y + std::max(0, (box.height - int(lines.size()) * line_height) / 2);
  g.set_font(font);
  g.set_foreground_color(foreground);
  g.set_background_color(background);
  for (auto i = std::size_t { 0 }; i < lines.size() and int(i) * line_height < box.height; ++i) {
    auto const width = metrics ? metrics->get_width(lines[i]) : label_glyph_width(lines[i]) * s.cell_width;
    auto const x = box.x + std::max(0, (box.width - width) / 2);
    if (not lines[i].empty()) {
      g.draw_string(lines[i], x, start + int(i) * line_height);
    }
  }
  g.set_font(base_font);
}

void draw_dashed_frame(Graphics &g, Rectangle const &bounds, Scale const &s) {
  auto const rect = scale_rect(bounds, s);
  if (rect.width <= 0 or rect.height <= 0) {
    return;
  }
  auto const right = rect.x + rect.width - 1;
  auto const bottom = rect.y + rect.height - 1;
  auto const hdash = std::max(1, s.cell_width / 4);
  auto const vdash = std::max(1, s.cell_height / 4);
  for (auto x = rect.x; x <= right; x += 2 * hdash) {
    auto const length = std::min(hdash, right - x + 1);
    g.draw_hline(x, rect.y, length);
    g.draw_hline(x, bottom, length);
  }
  for (auto y = rect.y; y <= bottom; y += 2 * vdash) {
    auto const length = std::min(vdash, bottom - y + 1);
    g.draw_vline(rect.x, y, length);
    g.draw_vline(right, y, length);
  }
}

Color blend(Color const &base, Color const &accent, double amount) {
  auto const mix = [amount](uint8_t a, uint8_t b) {
    return uint8_t(std::lround(double(a) * (1.0 - amount) + double(b) * amount));
  };
  return Color { mix(base.red(), accent.red()), mix(base.green(), accent.green()), mix(base.blue(), accent.blue()) };
}

constexpr double PALETTE_TINT = 0.15;
constexpr double PIE_TINT = 0.70;

// A straight line through two points; the pixel backend anti-aliases it.
void paint_segment(Graphics &g, double x0, double y0, double x1, double y1, Color const &color) {
  auto const points = std::array<PointF, 2> { PointF { x0, y0 }, PointF { x1, y1 } };
  g.set_foreground_color(color);
  g.set_background_color(color);
  g.draw_polyline(points, false);
}

// A quadratic bow between two points: the control point sits at the midpoint
// pushed perpendicular to the chord, so the curve leaves and meets the chord
// at an angle and returns to it at the endpoints.
void paint_curve(Graphics &g, double x0, double y0, double x1, double y1, Color const &color) {
  auto const dx = x1 - x0;
  auto const dy = y1 - y0;
  auto const length = std::hypot(dx, dy);
  if (length <= 0.0) {
    return;
  }
  constexpr double BOW = 0.05;
  auto const control_x = (x0 + x1) / 2.0 - dy * BOW;
  auto const control_y = (y0 + y1) / 2.0 + dx * BOW;
  auto const steps = std::max(8, int(std::ceil(length)));
  auto points = std::vector<PointF> { };
  points.reserve(std::size_t(steps + 1));
  for (auto i = 0; i <= steps; ++i) {
    auto const t = double(i) / double(steps);
    auto const u = 1.0 - t;
    points.push_back({ u * u * x0 + 2.0 * u * t * control_x + t * t * x1,
                       u * u * y0 + 2.0 * u * t * control_y + t * t * y1 });
  }
  g.set_foreground_color(color);
  g.set_background_color(color);
  g.draw_polyline(points, false);
}

// A filled ellipse with a ring border, used for pixel-mode circle boxes.
void paint_circle(Graphics &g, Rectangle const &rect, Color const &fill, Color const &border, int thickness) {
  auto const cx = double(rect.x) + double(rect.width - 1) / 2.0;
  auto const cy = double(rect.y) + double(rect.height - 1) / 2.0;
  auto const rx = double(std::max(1, rect.width - 1)) / 2.0;
  auto const ry = double(std::max(1, rect.height - 1)) / 2.0 / std::max(0.01, screen.get_unit_aspect_ratio());
  g.set_background_color(border);
  g.set_foreground_color(border);
  g.fill_ellipse({ cx, cy }, rx, ry);
  g.set_background_color(fill);
  g.set_foreground_color(fill);
  g.fill_ellipse({ cx, cy }, rx - thickness, ry - thickness);
}

// Fills a rectangle whose bottom-right corner is cut off at 45 degrees.
void fill_frame_tab(Graphics &g, Rectangle const &rect, int cut, Color const &color) {
  if (rect.width <= 0 or rect.height <= 0) {
    return;
  }
  auto const chamfer = double(std::min(cut, std::min(rect.width, rect.height)));
  auto const left = double(rect.x);
  auto const right = double(rect.x + rect.width);
  auto const top = double(rect.y);
  auto const bottom = double(rect.y + rect.height);
  auto const points = std::array<PointF, 5> { PointF { left, top }, PointF { right, top },
                                             PointF { right, bottom - chamfer }, PointF { right - chamfer, bottom },
                                             PointF { left, bottom } };
  g.set_background_color(color);
  g.set_foreground_color(color);
  g.fill_polygon(points);
}

// The frame title tab in pixel mode: the chip sits in the frame's top-left
// corner with a chamfered bottom-right corner and a border ring.
void paint_frame_tab(Graphics &g, Rectangle const &rect, Color const &fill, Color const &border, int thickness) {
  auto const cut = std::max(2, std::min(rect.width, rect.height) * 3 / 10);
  fill_frame_tab(g, rect, cut, border);
  auto const inner = Rectangle { rect.x + thickness, rect.y + thickness, rect.width - 2 * thickness, rect.height - 2 * thickness };
  fill_frame_tab(g, inner, std::max(0, cut - thickness), fill);
}

// A diamond on the pixel backend: the bounding rectangle stays transparent, so
// the outline and its fill follow the four sloping sides.
void paint_diamond(Graphics &g, Rectangle const &box, Color const &fill, Color const &border, int thickness) {
  auto const cx = double(box.x) + double(box.width - 1) / 2.0;
  auto const cy = double(box.y) + double(box.height - 1) / 2.0;
  auto const fill_diamond = [&](double half_width, double half_height, Color const &color) {
    if (half_width <= 0.0 or half_height <= 0.0) {
      return;
    }
    auto const points = std::array<PointF, 4> { PointF { cx, cy - half_height }, PointF { cx + half_width, cy },
                                               PointF { cx, cy + half_height }, PointF { cx - half_width, cy } };
    g.set_background_color(color);
    g.set_foreground_color(color);
    g.fill_polygon(points);
  };
  fill_diamond(double(std::max(1, box.width - 1)) / 2.0, double(std::max(1, box.height - 1)) / 2.0, border);
  fill_diamond(double(std::max(1, box.width - 1)) / 2.0 - thickness, double(std::max(1, box.height - 1)) / 2.0 - thickness, fill);
}

// The straight-edged box outlines as pixel-centre points; empty for shapes the
// delegate draws as glyphs or as an ellipse.
std::vector<PointF> box_polygon(Rectangle const &rect, DiagramBoxShape shape) {
  auto const left = double(rect.x);
  auto const top = double(rect.y);
  auto const right = double(rect.x + rect.width - 1);
  auto const bottom = double(rect.y + rect.height - 1);
  auto const mid_y = (top + bottom) / 2.0;
  switch (shape) {
  case DiagramBoxShape::HEXAGON: {
    auto const inset = double(std::min(rect.width / 3, rect.height / 2));
    return { { left + inset, top }, { right - inset, top }, { right, mid_y },
             { right - inset, bottom }, { left + inset, bottom }, { left, mid_y } };
  }
  case DiagramBoxShape::PARALLELOGRAM: {
    auto const slant = double(std::min(rect.width / 4, rect.height));
    return { { left + slant, top }, { right, top }, { right - slant, bottom }, { left, bottom } };
  }
  default:
    return { };
  }
}

void paint_box(Graphics &g, DiagramBox const &box, Colors const &colors, Scale const &s) {
  if (box.bounds.width < 1 or box.bounds.height < 1) {
    return;
  }
  if (box.shape == DiagramBoxShape::ACTIVATION) {
    auto const fill = box.fill_color.value_or(colors.activation_background);
    auto const border = box.border_color.value_or(colors.activation_border);
    auto rect = scale_rect(box.bounds, s);
    if (s.cell_height > 1) {
      // Messages run on the row centres, so the bar's top and bottom edges
      // meet the first and last message lines rather than extending half a
      // cell past them.
      auto const inset = s.cell_height / 2;
      rect.y += inset;
      rect.height = std::max(1, rect.height - 2 * inset + 1);
    }
    g.set_background_color(fill);
    g.set_foreground_color(border);
    g.set_stroke(box.border_stroke);
    g.fill_rect(rect);
    if (s.cell_width > 1 or s.cell_height > 1) {
      g.draw_rect(rect);
    }
    return;
  }
  auto const note = box.shape == DiagramBoxShape::NOTE;
  auto const frame = box.shape == DiagramBoxShape::FRAME;
  auto const palette = box.palette >= 0 ? colors.palette[std::size_t(std::clamp(box.palette, 0, int(colors.palette.size()) - 1))] : std::nullopt;
  auto const border = box.border_color.value_or(
      palette ? *palette : frame ? colors.frame_border : note ? colors.note_border : colors.box_border);
  auto const fill = box.fill_color.value_or(
      box.solid ? border : palette ? blend(colors.background, *palette, PALETTE_TINT) : note ? colors.note_background : colors.background);
  auto const foreground = box.foreground_color.value_or(colors.foreground);
  auto const pixel = s.cell_width > 1 or s.cell_height > 1;
  auto const cell_mode = not pixel;
  auto const rounded = box.shape == DiagramBoxShape::ROUNDED or box.shape == DiagramBoxShape::CIRCLE or
                       box.shape == DiagramBoxShape::STADIUM or box.shape == DiagramBoxShape::CYLINDER;
  if (cell_mode and box.shape == DiagramBoxShape::DIAMOND and box.bounds.height < 2 and not frame) {
    // A one-row diamond is a single glyph on its tinted cell.
    auto const cell = Rectangle { box.bounds.x, box.bounds.y, 1, 1 };
    g.set_background_color(fill);
    g.set_foreground_color(fill);
    g.fill_rect(cell);
    g.set_foreground_color(border);
    g.set_background_color(fill);
    g.draw_char(Char { U'◇' }, cell.x, cell.y);
    return;
  }
  auto const pixel_diamond = pixel and box.shape == DiagramBoxShape::DIAMOND and not frame;
  auto const pixel_circle = pixel and box.shape == DiagramBoxShape::CIRCLE and not frame;
  auto const pixel_polygon = pixel and not frame and
      (box.shape == DiagramBoxShape::HEXAGON or box.shape == DiagramBoxShape::PARALLELOGRAM);
  if (not frame and not pixel_diamond and not pixel_circle and not pixel_polygon) {
    g.set_background_color(fill);
    g.set_foreground_color(fill);
    if (rounded) {
      g.fill_rounded_rect(scale_rect(box.bounds, s));
    } else {
      g.fill_rect(scale_rect(box.bounds, s));
    }
  }
  // Text box glyphs fill their whole cell with the background, so a frame
  // outline must carry its own face instead of the previous box's fill.
  g.set_foreground_color(border);
  g.set_background_color(fill);
  g.set_stroke(frame ? Stroke::LIGHT : box.border_stroke);
  if (frame) {
    draw_dashed_frame(g, box.bounds, s);
  } else if (pixel_diamond) {
    auto const thickness = box.border_stroke == Stroke::HEAVY or box.border_stroke == Stroke::BOLD ? 2 : 1;
    paint_diamond(g, scale_rect(box.bounds, s), fill, border, thickness);
  } else if (pixel_circle) {
    auto const thickness = box.border_stroke == Stroke::HEAVY or box.border_stroke == Stroke::BOLD ? 2 : 1;
    paint_circle(g, scale_rect(box.bounds, s), fill, border, thickness);
  } else if (pixel_polygon) {
    auto const points = box_polygon(scale_rect(box.bounds, s), box.shape);
    g.fill_polygon(points);
    g.draw_polyline(points, true);
  } else if (not (cell_mode and rounded and box.bounds.height < 2)) {
    // One text row holds the fill and the label; a border glyph would overwrite the label.
    draw_box_outline(g, box, s);
  }
  if (not box.title.empty()) {
    auto const width = label_glyph_width(box.title);
    auto const title_x = frame ? box.bounds.x + 1
                               : box.title_left ? box.bounds.x + 2
                                                : box.bounds.x + std::max(0, (box.bounds.width - width) / 2);
    auto const title_y = box.bounds.y;
    if (frame) {
      // The frame kind sits on a chip in the top-left corner, as mermaid's
      // `alt` tab draws it.
      auto const tab = Rectangle { box.bounds.x, title_y, width + 2, 1 };
      auto const tab_rect = scale_rect(tab, s);
      if (s.cell_width > 1 or s.cell_height > 1) {
        paint_frame_tab(g, tab_rect, colors.frame_title_background, border, 2);
      } else {
        g.set_background_color(colors.frame_title_background);
        g.set_foreground_color(colors.frame_title_background);
        g.fill_rect(tab_rect);
      }
      g.set_foreground_color(foreground);
      g.set_background_color(std::nullopt);
      g.draw_string(box.title, title_x * s.cell_width, title_y * s.cell_height);
    } else {
      g.set_background_color(fill);
      g.fill_rect(scale_rect(Rectangle { title_x, title_y, width, 1 }, s));
      g.set_foreground_color(foreground);
      g.draw_string(box.title, title_x * s.cell_width, title_y * s.cell_height);
    }
  }
  auto const inset_x = not frame and box.bounds.width > 2 ? 1 : 0;
  auto const inset_y = not frame and box.bounds.height > 2 ? 1 : 0;
  auto const area = Rectangle { box.bounds.x + inset_x, box.bounds.y + inset_y, std::max(0, box.bounds.width - 2 * inset_x),
                                std::max(0, box.bounds.height - 2 * inset_y) };
  draw_text_block(g, box.text, area, foreground, fill, s, box.font_scale);
}

Char marker_glyph(GraphEdgeHead head, Point const &direction) {
  switch (head) {
  case GraphEdgeHead::NONE:
    return Char { ' ' };
  case GraphEdgeHead::CIRCLE:
    return Symbols::CIRCLE_WHITE;
  case GraphEdgeHead::CROSS:
    return Symbols::MULTIPLICATION_SIGN;
  case GraphEdgeHead::ARROW:
    if (direction.x > 0) {
      return Symbols::ARROW_RIGHT;
    }
    if (direction.x < 0) {
      return Symbols::ARROW_LEFT;
    }
    if (direction.y > 0) {
      return Symbols::ARROW_DOWN;
    }
    return Symbols::ARROW_UP;
  }
  return Char { ' ' };
}

void draw_marker(Graphics &g, Point const &at, Point const &before, GraphEdgeHead head, Color const &color, Scale const &s,
                 bool at_edge = false) {
  if (head == GraphEdgeHead::NONE) {
    return;
  }
  auto const direction = Point { (at.x > before.x) - (at.x < before.x), (at.y > before.y) - (at.y < before.y) };
  if (head == GraphEdgeHead::ARROW and (s.cell_width > 1 or s.cell_height > 1)) {
    // A pixel arrowhead whose tip sits on the line endpoint (the lifeline or
    // the activation bar edge) instead of a glyph centred on the cell.
    auto const centre = Point { at.x * s.cell_width + s.cell_width / 2, at.y * s.cell_height + s.cell_height / 2 };
    auto const reach = at_edge ? (direction.x != 0 ? s.cell_width : s.cell_height) / 2 : 0;
    auto const tip = Point { centre.x + direction.x * reach, centre.y + direction.y * reach };
    auto const length = double(std::max(4, (direction.x != 0 ? s.cell_width : s.cell_height) / 2));
    auto const half = double(std::max(2, int(length / 2)));
    auto const tip_point = PointF { double(tip.x), double(tip.y) };
    auto const base = PointF { tip_point.x - double(direction.x) * length, tip_point.y - double(direction.y) * length };
    auto const perpendicular = PointF { -double(direction.y) * half, double(direction.x) * half };
    g.set_foreground_color(color);
    g.set_background_color(color);
    g.fill_triangle(tip_point, { base.x + perpendicular.x, base.y + perpendicular.y },
                    { base.x - perpendicular.x, base.y - perpendicular.y });
    return;
  }
  g.set_foreground_color(color);
  g.set_background_color(std::nullopt);
  g.draw_char(marker_glyph(head, direction), at.x * s.cell_width, at.y * s.cell_height);
}

void paint_line(Graphics &g, DiagramLine const &line, Colors const &colors, Scale const &s) {
  if (line.points.size() < 2 or line.style == GraphEdgeLine::INVISIBLE) {
    return;
  }
  auto const palette_color = line.palette >= 0
      ? colors.palette[std::size_t(std::clamp(line.palette, 0, int(colors.palette.size()) - 1))]
      : std::nullopt;
  auto const color = line.color.value_or(palette_color.value_or(
      line.lifeline ? colors.lifeline : line.grid ? colors.grid : colors.line));
  g.set_foreground_color(color);
  g.set_background_color(std::nullopt);
  g.set_stroke(line.style == GraphEdgeLine::THICK ? Stroke::HEAVY : Stroke::LIGHT);
  auto const dashed = line.style == GraphEdgeLine::DASHED or line.style == GraphEdgeLine::DOTTED;
  auto const dash = line.style == GraphEdgeLine::DOTTED ? 1 : 2;
  constexpr int gap = 1;
  // Lines run through cell centres: a one-cell text cell maps to a pixel
  // cell whose centre is half a cell in from its origin.
  auto const cell_x = [&](int x) { return x * s.cell_width + s.cell_width / 2; };
  auto const cell_y = [&](int y) { return y * s.cell_height + s.cell_height / 2; };
  auto draw_run = [&](bool horizontal, int from, int to, int fixed, int trim_from, int trim_to) {
    auto const start = (horizontal ? cell_x(from) : cell_y(from)) + trim_from;
    auto const finish = (horizontal ? cell_x(to) : cell_y(to)) - trim_to;
    if (not dashed) {
      if (horizontal) {
        g.draw_hline(start, cell_y(fixed), std::max(0, finish - start + 1));
      } else {
        auto const top = start - (line.grid ? s.cell_height / 2 : 0);
        auto const length = std::max(0, finish - start + 1 + (line.grid ? s.cell_height : 0));
        g.draw_vline(cell_x(fixed), top, length);
      }
      return;
    }
    if (s.cell_width > 1 or s.cell_height > 1) {
      // Pixel dashes are short dots like mermaid's, not cell-long blocks.
      auto const axis = horizontal ? s.cell_width : s.cell_height;
      auto const step_px = std::max(1, line.style == GraphEdgeLine::DOTTED ? axis / 4 : axis / 3);
      auto const span = std::abs(finish - start) + 1;
      auto const direction = finish >= start ? 1 : -1;
      for (auto at = 0; at < span; at += 2 * step_px) {
        auto const length = std::min(step_px, span - at);
        if (horizontal) {
          g.draw_hline(start + direction * at, cell_y(fixed), length);
        } else {
          g.draw_vline(cell_x(fixed), start + direction * at, length);
        }
      }
      return;
    }
    for (auto at = from; at <= to; at += dash + gap) {
      auto const length = std::min(dash, to - at + 1);
      // Dashes cover whole cells along the axis so the last one ends at the
      // destination cell edge instead of overshooting it.
      if (horizontal) {
        g.draw_hline(at * s.cell_width, cell_y(fixed), length * s.cell_width);
      } else {
        g.draw_vline(cell_x(fixed), at * s.cell_height, length * s.cell_height);
      }
    }
  };
  for (auto i = std::size_t { 0 }; i + 1 < line.points.size(); ++i) {
    auto const &a = line.points[i];
    auto const &b = line.points[i + 1];
    if (line.curved) {
      paint_curve(g, cell_x(a.x), cell_y(a.y), cell_x(b.x), cell_y(b.y), color);
    } else if (a.y == b.y) {
      auto trim_from = 0;
      auto trim_to = 0;
      if (i == 0 and line.tail_at_edge) {
        if (a.x < b.x) {
          trim_from = s.cell_width / 2;
        } else if (a.x > b.x) {
          trim_to = s.cell_width / 2;
        }
      }
      draw_run(true, std::min(a.x, b.x), std::max(a.x, b.x), a.y, trim_from, trim_to);
    } else if (a.x == b.x) {
      auto trim_from = 0;
      auto trim_to = 0;
      if (i == 0 and line.tail_at_edge) {
        if (a.y < b.y) {
          trim_from = s.cell_height / 2;
        } else if (a.y > b.y) {
          trim_to = s.cell_height / 2;
        }
      }
      draw_run(false, std::min(a.y, b.y), std::max(a.y, b.y), a.x, trim_from, trim_to);
    } else {
      paint_segment(g, cell_x(a.x), cell_y(a.y), cell_x(b.x), cell_y(b.y), color);
    }
  }
  draw_marker(g, line.points.back(), line.points[line.points.size() - 2], line.head, color, s, line.head_at_edge);
  draw_marker(g, line.points.front(), line.points[1], line.tail, color, s);
  if (not line.label.empty()) {
    auto const width = label_glyph_width(line.label);
    auto const label_x = std::max(0, line.label_position.x);
    auto const pill_x = std::max(0, label_x - 1);
    auto const pill = Rectangle { pill_x, line.label_position.y, width + 2, 1 };
    g.set_background_color(colors.background);
    g.fill_rect(scale_rect(pill, s));
    g.set_foreground_color(color);
    g.set_background_color(colors.background);
    g.draw_string(line.label, label_x * s.cell_width, line.label_position.y * s.cell_height);
  }
}

void paint_fill(Graphics &g, DiagramFill const &fill, Colors const &colors, Scale const &s) {
  if (fill.bounds.empty()) {
    return;
  }
  auto const index = std::size_t(std::clamp(fill.palette < 0 ? 0 : fill.palette, 0, int(colors.palette.size()) - 1));
  auto const color = fill.color.value_or(colors.palette[index].value_or(colors.foreground));
  auto rect = scale_rect(fill.bounds, s);
  if (fill.swatch) {
    // A legend chip sits inset so adjacent chips read as separate squares.
    auto const inset = std::min(rect.width, rect.height) / 16;
    rect = { rect.x + inset, rect.y + inset, rect.width - 2 * inset, rect.height - 2 * inset };
  }
  if (fill.overlay) {
    g.blend_rect(rect, blend(colors.background, color, PALETTE_TINT), fill.opacity);
    return;
  }
  g.set_background_color(color);
  g.set_foreground_color(color);
  g.fill_rect(rect);
}

void paint_label(Graphics &g, DiagramLabel const &label, Colors const &colors, Scale const &s) {
  if (label.text.empty()) {
    return;
  }
  auto const base_font = g.get_font();
  auto font = base_font;
  if (label.font_scale != 1.0) {
    font.set_size(std::max(1, int(std::lround(double(base_font.get_size()) * label.font_scale))));
  }
  auto metrics = screen.get_text_metrics(font);
  auto const line_height = std::max(1, metrics ? metrics->get_line_height() : s.cell_height);
  auto const text_width = metrics ? metrics->get_width(label.text) : label_glyph_width(label.text) * s.cell_width;
  auto const area = scale_rect(Rectangle { label.position.x, label.position.y, label.width > 0 ? label.width : 1,
                                             label.height > 0 ? label.height : 1 }, s);
  auto const x = label.width > 0 ? area.x + (area.width - text_width) / 2 : label.position.x * s.cell_width;
  auto const y = label.height > 0 ? area.y + (area.height - line_height) / 2 : label.position.y * s.cell_height;
  g.set_font(font);
  g.set_foreground_color(label.axis ? colors.axis : label.foreground.value_or(colors.foreground));
  g.set_background_color(std::nullopt);
  g.draw_string(label.text, x, y, label.bold ? std::optional<Attributes> { Attribute::BOLD } : std::nullopt);
  g.set_font(base_font);
}

void paint_pie(Graphics &g, DiagramPie const &pie, Colors const &colors, Scale const &s) {
  if (pie.slices.empty() or pie.radius_x <= 0.0 or pie.radius_y <= 0.0) {
    return;
  }
  auto const cx = (double(pie.center.x) + 0.5) * s.cell_width;
  auto const cy = (double(pie.center.y) + 0.5) * s.cell_height;
  // The scene's radii keep the disc round on a 2:1 cell; the screen's unit
  // aspect is how one drawing unit is displayed, so a terminal that stretches
  // its sixel cell to the physical font cell scales the vertical radius by
  // 2 over the displayed cell aspect.
  auto const cell_aspect = double(s.cell_height) * screen.get_unit_aspect_ratio() / double(s.cell_width);
  auto const rx = pie.radius_x * s.cell_width;
  auto const ry = pie.radius_y * s.cell_height * 2.0 / cell_aspect;
  auto const border = colors.pie_border;
  auto const thickness = std::max(1, s.cell_width / 5);
  auto const total = [&] {
    auto sum = 0.0;
    for (auto const &slice : pie.slices) {
      sum += std::max(0.0, slice.fraction);
    }
    return sum;
  }();
  if (total <= 0.0) {
    return;
  }
  // Cumulative end angle of each slice, clockwise from 12 o'clock.
  auto bounds = std::vector<double> { };
  auto cumulative = 0.0;
  for (auto const &slice : pie.slices) {
    cumulative += std::max(0.0, slice.fraction) / total;
    bounds.push_back(cumulative * 2.0 * std::numbers::pi);
  }

  auto const slice_color = [&](std::size_t index) {
    auto const palette = std::size_t(std::clamp(pie.slices[index].palette, 0, int(colors.palette.size()) - 1));
    auto const accent = colors.palette[palette].value_or(colors.palette[0].value_or(colors.foreground));
    return blend(colors.background, accent, PIE_TINT);
  };
  auto const point_at = [&](double angle) {
    return PointF { cx + rx * std::sin(angle), cy - ry * std::cos(angle) };
  };
  auto previous_angle = 0.0;
  for (auto i = std::size_t { 0 }; i < pie.slices.size(); ++i) {
    auto const end = bounds[i];
    auto const span = end - previous_angle;
    if (span > 0.0) {
      auto const steps = std::max(2, int(std::ceil(std::max(rx, ry) * span)));
      auto polygon = std::vector<PointF> { };
      polygon.reserve(std::size_t(steps + 2));
      polygon.push_back({ cx, cy });
      for (auto step = 0; step <= steps; ++step) {
        polygon.push_back(point_at(previous_angle + span * double(step) / double(steps)));
      }
      auto const color = slice_color(i);
      g.set_background_color(color);
      g.set_foreground_color(color);
      g.fill_polygon(polygon);
    }
    previous_angle = end;
  }
  // The ring and separators sit over the filled wedges; the ring is inset by
  // half its stroke so its outer edge follows the disc, and every separator
  // runs from the centre to the ring, including the 12 o'clock seam.
  auto const ring_stroke = thickness > 1 ? Stroke::HEAVY : Stroke::LIGHT;
  auto const ring_width = ring_stroke == Stroke::HEAVY ? 2.0 : 1.0;
  auto const previous_stroke = g.get_stroke();
  g.set_stroke(ring_stroke);
  g.set_foreground_color(border);
  g.set_background_color(std::nullopt);
  g.draw_ellipse({ cx, cy }, std::max(0.0, rx - ring_width / 2.0), std::max(0.0, ry - ring_width / 2.0));

  auto draw_separator = [&](double angle) {
    auto const edge = point_at(angle);
    auto const line = std::array<PointF, 2> { PointF { cx, cy }, edge };
    g.draw_polyline(line, false);
  };
  draw_separator(0.0);
  for (auto i = std::size_t { 0 }; i + 1 < bounds.size(); ++i) {
    draw_separator(bounds[i]);
  }
  g.set_stroke(previous_stroke);
}

class DiagramViewUI final: public laf::ComponentUI {
public:
  void install_ui(std::shared_ptr<Component> const &c) override {
    ComponentUI::install_ui(c);
    c->set_opaque(true);
  }

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
    auto const &view = static_cast<DiagramView const &>(*c);
    auto const scene = view.get_scene();
    if (not scene or view.get_width() <= 0 or view.get_height() <= 0) {
      return;
    }
    auto const colors = get_colors(view, scene->palette);
    auto const s = get_scale();
    g.set_background_color(colors.background);
    for (auto const &fill : scene->fills) {
      if (not fill.overlay) {
        paint_fill(g, fill, colors, s);
      }
    }
    // Frame fills go under the lifelines; the frame outline and title sit
    // over them, while the frame interior stays transparent to its contents.
    for (auto const &box : scene->boxes) {
      if (box.shape == DiagramBoxShape::FRAME and box.fill_color) {
        g.set_background_color(*box.fill_color);
        g.fill_rect(scale_rect(box.bounds, s));
      }
    }
    for (auto const &line : scene->lines) {
      if (not line.over_boxes) {
        paint_line(g, line, colors, s);
      }
    }
    for (auto const &fill : scene->fills) {
      if (fill.overlay) {
        paint_fill(g, fill, colors, s);
      }
    }
    for (auto const &box : scene->boxes) {
      paint_box(g, box, colors, s);
    }
    for (auto const &pie : scene->pies) {
      paint_pie(g, pie, colors, s);
    }
    for (auto const &line : scene->lines) {
      if (line.over_boxes) {
        paint_line(g, line, colors, s);
      }
    }
    auto axis_end = std::optional<int> { };
    for (auto const &label : scene->labels) {
      // On the cell backend a full date is wider than one tick column; drop a
      // label that would overprint the previous one instead of garbling both.
      if (s.cell_width == 1 and s.cell_height == 1 and label.axis and label.width > 0) {
        auto font = g.get_font();
        if (label.font_scale != 1.0) {
          font.set_size(std::max(1, int(std::lround(double(font.get_size()) * label.font_scale))));
        }
        auto metrics = screen.get_text_metrics(font);
        auto const width = metrics ? metrics->get_width(label.text) : label_glyph_width(label.text);
        auto const start = label.position.x + (label.width - width) / 2;
        if (axis_end and start < *axis_end) {
          continue;
        }
        axis_end = start + width;
      }
      paint_label(g, label, colors, s);
    }
  }
};

}

DiagramView::DiagramView(std::shared_ptr<DiagramScene const> scene) :
    scene(std::move(scene)) {
}

std::shared_ptr<laf::ComponentUI> DiagramView::create_ui() {
  return std::make_shared<DiagramViewUI>();
}

}
