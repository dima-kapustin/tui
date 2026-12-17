#include <tui++/graph/SixelGraphViewUI.h>

#include <tui++/Char.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/GraphView.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

namespace tui::laf {

namespace {

struct Pixels {
  int cell_width = 1;
  int cell_height = 1;
};

Pixels get_pixels() {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return { };
  }
  return { std::max(1, metrics->get_char_width('M')), std::max(1, metrics->get_line_height()) };
}

Rectangle to_pixels(Rectangle const &rect, Pixels const &p) {
  return { rect.x * p.cell_width, rect.y * p.cell_height, rect.width * p.cell_width,
           rect.height * p.cell_height };
}

Point center_of(Point const &cell, Pixels const &p) {
  return { cell.x * p.cell_width + p.cell_width / 2, cell.y * p.cell_height + p.cell_height / 2 };
}

void set_solid(Graphics &g, Color const &color) {
  g.set_foreground_color(color);
  g.set_background_color(color);
  g.set_stroke(Stroke::LIGHT);
}

int line_width(Stroke stroke) {
  return stroke == Stroke::HEAVY or stroke == Stroke::BOLD ? 2 : 1;
}

// Fills pixels with the line color: fill_rect picks the background when one is
// set, and node outlines run while the node fill owns the background.
void fill_line_pixels(Graphics &g, int x, int y, int width, int height) {
  auto const background = g.get_background_color();
  g.set_background_color(g.get_foreground_color());
  g.fill_rect(x, y, width, height);
  g.set_background_color(background);
}

void draw_pixel_line(Graphics &g, Point const &a, Point const &b, int thickness) {
  auto const steps = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y));
  if (steps == 0) {
    fill_line_pixels(g, a.x - thickness / 2, a.y - thickness / 2, thickness, thickness);
    return;
  }
  for (auto step = 0; step <= steps; ++step) {
    auto const x = a.x + (b.x - a.x) * step / steps;
    auto const y = a.y + (b.y - a.y) * step / steps;
    fill_line_pixels(g, x - thickness / 2, y - thickness / 2, thickness, thickness);
  }
}

void draw_pixel_arc(Graphics &g, double cx, double cy, double rx, double ry, double start, double finish, int thickness) {
  auto const steps = std::max(8, int(std::ceil((std::abs(rx) + std::abs(ry)) * std::abs(finish - start) / 2.0)));
  for (auto step = 0; step <= steps; ++step) {
    auto const angle = start + (finish - start) * double(step) / double(steps);
    auto const x = int(std::lround(cx + rx * std::cos(angle)));
    auto const y = int(std::lround(cy + ry * std::sin(angle)));
    fill_line_pixels(g, x - thickness / 2, y - thickness / 2, thickness, thickness);
  }
}

void draw_pixel_ellipse(Graphics &g, double cx, double cy, double rx, double ry, int thickness) {
  draw_pixel_arc(g, cx, cy, rx, ry, 0.0, 2.0 * std::numbers::pi, thickness);
}

// Draws the node outline in pixels: the true shapes a cell grid can only
// approximate, so the sixel outlines follow the geometry.
void draw_node_shape(Graphics &g, Rectangle const &box, GraphNodeShape shape, int thickness) {
  auto const left = box.x;
  auto const top = box.y;
  auto const right = box.right() - 1;
  auto const bottom = box.bottom() - 1;
  auto const cx = double(left) + double(box.width - 1) / 2.0;
  auto const cy = double(top) + double(box.height - 1) / 2.0;
  auto const rx = double(std::max(1, box.width - 1)) / 2.0;
  auto const ry = double(std::max(1, box.height - 1)) / 2.0;
  switch (shape) {
  case GraphNodeShape::ROUNDED:
    g.draw_rounded_rect(box);
    return;
  case GraphNodeShape::CIRCLE:
    draw_pixel_ellipse(g, cx, cy, rx, ry, thickness);
    return;
  case GraphNodeShape::STADIUM: {
    auto const radius = std::min(double(box.width) / 2.0, double(box.height) / 2.0);
    auto const inner = std::max(0.0, rx - radius);
    draw_pixel_arc(g, cx - inner, cy, radius, radius, std::numbers::pi / 2.0, 3.0 * std::numbers::pi / 2.0, thickness);
    draw_pixel_arc(g, cx + inner, cy, radius, radius, -std::numbers::pi / 2.0, std::numbers::pi / 2.0, thickness);
    if (inner > 0.0) {
      auto const span = int(std::lround(inner));
      draw_pixel_line(g, { int(std::lround(cx)) - span, top }, { int(std::lround(cx)) + span, top }, thickness);
      draw_pixel_line(g, { int(std::lround(cx)) - span, bottom }, { int(std::lround(cx)) + span, bottom }, thickness);
    }
    return;
  }
  case GraphNodeShape::CYLINDER: {
    auto const cap = double(std::max(2, box.height / 4));
    auto const cap_ry = cap / 2.0;
    auto const body_top = double(top) + cap_ry;
    auto const body_bottom = double(bottom) - cap_ry;
    draw_pixel_ellipse(g, cx, body_top, rx, cap_ry, thickness);
    draw_pixel_arc(g, cx, body_bottom, rx, cap_ry, 0.0, std::numbers::pi, thickness);
    draw_pixel_line(g, { left, int(std::lround(body_top)) }, { left, int(std::lround(body_bottom)) }, thickness);
    draw_pixel_line(g, { right, int(std::lround(body_top)) }, { right, int(std::lround(body_bottom)) }, thickness);
    return;
  }
  case GraphNodeShape::DIAMOND: {
    auto const mid_x = left + box.width / 2;
    auto const mid_y = top + box.height / 2;
    draw_pixel_line(g, { mid_x, top }, { right, mid_y }, thickness);
    draw_pixel_line(g, { right, mid_y }, { mid_x, bottom }, thickness);
    draw_pixel_line(g, { mid_x, bottom }, { left, mid_y }, thickness);
    draw_pixel_line(g, { left, mid_y }, { mid_x, top }, thickness);
    return;
  }
  case GraphNodeShape::HEXAGON: {
    auto const inset = std::min(box.width / 3, box.height / 2);
    auto const mid_y = top + box.height / 2;
    draw_pixel_line(g, { left + inset, top }, { right - inset, top }, thickness);
    draw_pixel_line(g, { right - inset, top }, { right, mid_y }, thickness);
    draw_pixel_line(g, { right, mid_y }, { right - inset, bottom }, thickness);
    draw_pixel_line(g, { right - inset, bottom }, { left + inset, bottom }, thickness);
    draw_pixel_line(g, { left + inset, bottom }, { left, mid_y }, thickness);
    draw_pixel_line(g, { left, mid_y }, { left + inset, top }, thickness);
    return;
  }
  case GraphNodeShape::PARALLELOGRAM: {
    auto const slant = std::min(box.width / 4, box.height);
    draw_pixel_line(g, { left + slant, top }, { right, top }, thickness);
    draw_pixel_line(g, { right, top }, { right - slant, bottom }, thickness);
    draw_pixel_line(g, { right - slant, bottom }, { left, bottom }, thickness);
    draw_pixel_line(g, { left, bottom }, { left + slant, top }, thickness);
    return;
  }
  default:
    g.draw_rect(box);
    return;
  }
}

bool point_in_polygon(std::array<Point, 6> const &points, std::size_t count, double x, double y) {
  auto inside = false;
  for (auto i = std::size_t { 0 }, j = count - 1; i < count; j = i++) {
    auto const xi = double(points[i].x);
    auto const yi = double(points[i].y);
    auto const xj = double(points[j].x);
    auto const yj = double(points[j].y);
    if ((yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi) {
      inside = not inside;
    }
  }
  return inside;
}

bool inside_node_shape(Rectangle const &box, GraphNodeShape shape, int x, int y) {
  auto const left = box.x;
  auto const top = box.y;
  auto const right = box.right() - 1;
  auto const bottom = box.bottom() - 1;
  auto const cx = double(left) + double(box.width - 1) / 2.0;
  auto const cy = double(top) + double(box.height - 1) / 2.0;
  auto const rx = std::max(0.5, double(box.width - 1) / 2.0);
  auto const ry = std::max(0.5, double(box.height - 1) / 2.0);
  auto const px = double(x);
  auto const py = double(y);
  switch (shape) {
  case GraphNodeShape::CIRCLE:
    return ((px - cx) / rx) * ((px - cx) / rx) + ((py - cy) / ry) * ((py - cy) / ry) <= 1.0;
  case GraphNodeShape::DIAMOND: {
    auto const mid_x = double(left) + double(box.width) / 2.0;
    auto const mid_y = double(top) + double(box.height) / 2.0;
    return std::abs(px - mid_x) / (double(box.width) / 2.0) + std::abs(py - mid_y) / (double(box.height) / 2.0) <= 1.0;
  }
  case GraphNodeShape::STADIUM: {
    auto const radius = std::min(double(box.width), double(box.height)) / 2.0;
    auto const inner = std::max(0.0, rx - radius);
    auto const dx = std::max(0.0, std::abs(px - cx) - inner);
    auto const dy = py - cy;
    return dx * dx + dy * dy <= radius * radius;
  }
  case GraphNodeShape::HEXAGON: {
    auto const inset = double(std::min(box.width / 3, box.height / 2));
    auto const mid_y = double(top) + double(box.height) / 2.0;
    auto const points = std::array<Point, 6> { Point { left + int(inset), top }, Point { right - int(inset), top },
                                              Point { right, int(mid_y) }, Point { right - int(inset), bottom },
                                              Point { left + int(inset), bottom }, Point { left, int(mid_y) } };
    return point_in_polygon(points, points.size(), px, py);
  }
  case GraphNodeShape::PARALLELOGRAM: {
    auto const slant = double(std::min(box.width / 4, box.height));
    auto const points = std::array<Point, 6> { Point { left + int(slant), top }, Point { right, top },
                                              Point { right - int(slant), bottom }, Point { left, bottom },
                                              Point { }, Point { } };
    return point_in_polygon(points, 4, px, py);
  }
  case GraphNodeShape::CYLINDER: {
    auto const cap = double(std::max(2, box.height / 4));
    auto const cap_ry = cap / 2.0;
    auto const body_top = double(top) + cap_ry;
    auto const body_bottom = double(bottom) - cap_ry;
    if (px >= left and px <= right and py >= body_top and py <= body_bottom) {
      return true;
    }
    auto const dx = (px - cx) / rx;
    auto const top_dy = (py - body_top) / cap_ry;
    if (dx * dx + top_dy * top_dy <= 1.0) {
      return true;
    }
    auto const bottom_dy = (py - body_bottom) / cap_ry;
    return dx * dx + bottom_dy * bottom_dy <= 1.0;
  }
  default:
    return px >= left and px <= right and py >= top and py <= bottom;
  }
}

// Fills the pixels inside the drawn outline row by row, so a diamond or a
// circle leaves the backdrop visible outside its silhouette.
void fill_node_shape(Graphics &g, Rectangle const &box, GraphNodeShape shape, Color const &color) {
  set_solid(g, color);
  if (shape == GraphNodeShape::SQUARE) {
    g.fill_rect(box);
    return;
  }
  for (auto y = box.y; y < box.bottom(); ++y) {
    auto first = box.right();
    auto last = box.x - 1;
    for (auto x = box.x; x < box.right(); ++x) {
      if (inside_node_shape(box, shape, x, y)) {
        if (first == box.right()) {
          first = x;
        }
        last = x;
      }
    }
    if (first <= last) {
      g.fill_rect(first, y, last - first + 1, 1);
    }
  }
}

// Walks the pixel ray from a port cell centre into the node until it enters
// the drawn shape, so a route meets a slanted or curved outline instead of the
// corner of the bounding box.
std::optional<Point> shape_anchor(Rectangle const &cell_box, GraphNodeShape shape, Point const &from, Point const &direction, Pixels const &p) {
  auto const box = to_pixels(cell_box, p);
  if (inside_node_shape(box, shape, from.x, from.y)) {
    return std::nullopt;
  }
  auto const limit = std::max(box.width, box.height) + 2 * std::max(p.cell_width, p.cell_height);
  for (auto step = 1; step <= limit; ++step) {
    auto const x = from.x + direction.x * step;
    auto const y = from.y + direction.y * step;
    if (inside_node_shape(box, shape, x, y)) {
      return Point { x, y };
    }
  }
  return std::nullopt;
}

bool adjacent_port_cell(Point const &cell, Rectangle const &bounds) {
  auto const in_x = cell.x >= bounds.x and cell.x < bounds.right();
  auto const in_y = cell.y >= bounds.y and cell.y < bounds.bottom();
  auto const horizontal_side = (cell.y == bounds.y - 1 or cell.y == bounds.bottom()) and in_x;
  auto const vertical_side = (cell.x == bounds.x - 1 or cell.x == bounds.right()) and in_y;
  return horizontal_side or vertical_side;
}

void draw_route(Graphics &g, GraphScene const &scene, GraphSceneEdge const &edge, Color const &color, Stroke stroke, Pixels const &p) {
  if (edge.points.size() < 2 or edge.line == GraphEdgeLine::INVISIBLE) {
    return;
  }
  struct CurvePoint {
    double x = 0.0;
    double y = 0.0;
  };
  auto points = std::vector<CurvePoint> { };
  points.reserve(edge.points.size());
  for (auto const &cell : edge.points) {
    auto const center = center_of(cell, p);
    if (points.empty() or points.back().x != double(center.x) or points.back().y != double(center.y)) {
      points.push_back({ double(center.x), double(center.y) });
    }
  }
  if (points.size() < 2) {
    return;
  }

  auto const dashed = edge.line == GraphEdgeLine::DASHED or edge.line == GraphEdgeLine::DOTTED;
  auto const dotted = edge.line == GraphEdgeLine::DOTTED;
  auto const dash = dotted ? std::max(2, p.cell_height / 10) : std::max(2, p.cell_width / 2);
  auto const gap = dotted ? std::max(2, p.cell_height / 6) : dash;
  auto const thick = edge.line == GraphEdgeLine::THICK;
  auto const line_stroke = thick and stroke == Stroke::LIGHT ? Stroke::HEAVY : stroke;
  set_solid(g, color);
  g.set_stroke(line_stroke);

  auto const boundary_point = [&](CurvePoint const &point, CurvePoint const &direction,
                                  std::optional<std::size_t> node_index) -> CurvePoint {
    if (not node_index or *node_index >= scene.nodes.size()) {
      return point;
    }
    auto const length = std::hypot(direction.x, direction.y);
    if (length <= 0.0) {
      return point;
    }
    auto const &node = scene.nodes[*node_index];
    auto const box = to_pixels(node.bounds, p);
    auto const ux = direction.x / length;
    auto const uy = direction.y / length;
    auto const reach = double(std::max(box.width, box.height)) + 2.0 * std::max(p.cell_width, p.cell_height);
    auto const steps = std::max(16, int(std::ceil(reach * 2.0)));
    for (auto step = 0; step <= steps; ++step) {
      auto const offset = -reach + 2.0 * reach * double(step) / double(steps);
      auto const x = point.x + ux * offset;
      auto const y = point.y + uy * offset;
      if (inside_node_shape(box, node.shape, int(std::lround(x)), int(std::lround(y)))) {
        return { x, y };
      }
    }
    return point;
  };
  if (edge.source_node) {
    auto const &tip = points.front();
    auto const &next = points[1];
    points.front() = boundary_point(tip, { tip.x - next.x, tip.y - next.y }, edge.source_node);
  }
  if (edge.target_node and points.size() >= 2) {
    auto const &tip = points.back();
    auto const &previous = points[points.size() - 2];
    points.back() = boundary_point(tip, { tip.x - previous.x, tip.y - previous.y }, edge.target_node);
  }

  auto samples = std::vector<CurvePoint> { };
  auto add_line = [&](CurvePoint const &to) {
    auto const from = samples.back();
    auto const length = std::hypot(to.x - from.x, to.y - from.y);
    if (length <= 0.0) {
      return;
    }
    auto const steps = std::max(1, int(std::ceil(length)));
    for (auto step = 1; step <= steps; ++step) {
      auto const t = double(step) / double(steps);
      samples.push_back({ from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t });
    }
  };
  auto add_cubic = [&](CurvePoint const &c1, CurvePoint const &c2, CurvePoint const &end) {
    auto const from = samples.back();
    auto const length = std::hypot(c1.x - from.x, c1.y - from.y) + std::hypot(c2.x - c1.x, c2.y - c1.y) +
                        std::hypot(end.x - c2.x, end.y - c2.y);
    auto const steps = std::max(8, int(std::ceil(length)));
    for (auto step = 1; step <= steps; ++step) {
      auto const t = double(step) / double(steps);
      auto const u = 1.0 - t;
      samples.push_back({ u * u * u * from.x + 3.0 * u * u * t * c1.x + 3.0 * u * t * t * c2.x + t * t * t * end.x,
                          u * u * u * from.y + 3.0 * u * u * t * c1.y + 3.0 * u * t * t * c2.y + t * t * t * end.y });
    }
  };

  // Follows the routed points with Mermaid's default D3 curveBasis: two
  // points stay straight, three or more become a uniform cubic B-spline with
  // linear end segments.
  samples.push_back(points.front());
  if (edge.curved and points.size() > 2) {
    auto const &p0 = points[0];
    auto const &p1 = points[1];
    add_line({ (5.0 * p0.x + p1.x) / 6.0, (5.0 * p0.y + p1.y) / 6.0 });
    for (auto i = std::size_t { 1 }; i + 1 < points.size(); ++i) {
      auto const &previous = points[i - 1];
      auto const &current = points[i];
      auto const &next = points[i + 1];
      auto const c1 = CurvePoint { (2.0 * previous.x + current.x) / 3.0,
                                   (2.0 * previous.y + current.y) / 3.0 };
      auto const c2 = CurvePoint { (previous.x + 2.0 * current.x) / 3.0,
                                   (previous.y + 2.0 * current.y) / 3.0 };
      auto const finish = CurvePoint { (previous.x + 4.0 * current.x + next.x) / 6.0,
                                       (previous.y + 4.0 * current.y + next.y) / 6.0 };
      add_cubic(c1, c2, finish);
    }
    auto const &previous = points[points.size() - 2];
    auto const &current = points[points.size() - 1];
    auto const c1 = CurvePoint { (2.0 * previous.x + current.x) / 3.0,
                                 (2.0 * previous.y + current.y) / 3.0 };
    auto const c2 = CurvePoint { (previous.x + 2.0 * current.x) / 3.0,
                                 (previous.y + 2.0 * current.y) / 3.0 };
    auto const finish = CurvePoint { (previous.x + 5.0 * current.x) / 6.0,
                                     (previous.y + 5.0 * current.y) / 6.0 };
    add_cubic(c1, c2, finish);
    add_line(current);
  } else {
    for (auto i = std::size_t { 1 }; i < points.size(); ++i) {
      add_line(points[i]);
    }
  }

  auto const thickness = line_width(line_stroke);
  auto const double_line = line_stroke == Stroke::DOUBLE;
  auto const draw_dot = [&](CurvePoint const &point, CurvePoint const &tangent) {
    if (double_line) {
      auto const length = std::hypot(tangent.x, tangent.y);
      auto const nx = length > 0.0 ? -tangent.y / length : 0.0;
      auto const ny = length > 0.0 ? tangent.x / length : 0.0;
      fill_line_pixels(g, int(std::lround(point.x + nx)), int(std::lround(point.y + ny)), 1, 1);
      fill_line_pixels(g, int(std::lround(point.x - nx)), int(std::lround(point.y - ny)), 1, 1);
      return;
    }
    fill_line_pixels(g, int(std::lround(point.x)) - thickness / 2, int(std::lround(point.y)) - thickness / 2,
                     thickness, thickness);
  };
  auto previous = CurvePoint { };
  auto distance = 0.0;
  for (auto i = std::size_t { 0 }; i < samples.size(); ++i) {
    auto const &point = samples[i];
    if (i > 0) {
      distance += std::hypot(point.x - previous.x, point.y - previous.y);
    }
    if (not dashed or std::fmod(distance, dash + gap) < dash) {
      auto const &before = samples[i > 0 ? i - 1 : i];
      auto const &after = samples[i + 1 < samples.size() ? i + 1 : i];
      draw_dot(point, CurvePoint { after.x - before.x, after.y - before.y });
    }
    previous = point;
  }

  auto const fill_pixel = [&](int x, int y) {
    fill_line_pixels(g, x, y, 1, 1);
  };
  auto const fill_triangle = [&](CurvePoint const &a, CurvePoint const &b, CurvePoint const &c) {
    auto const min_x = int(std::floor(std::min({ a.x, b.x, c.x })));
    auto const max_x = int(std::ceil(std::max({ a.x, b.x, c.x })));
    auto const min_y = int(std::floor(std::min({ a.y, b.y, c.y })));
    auto const max_y = int(std::ceil(std::max({ a.y, b.y, c.y })));
    auto const edge = [](CurvePoint const &p1, CurvePoint const &p2, double x, double y) {
      return (p2.x - p1.x) * (y - p1.y) - (p2.y - p1.y) * (x - p1.x);
    };
    for (auto y = min_y; y <= max_y; ++y) {
      for (auto x = min_x; x <= max_x; ++x) {
        auto const e0 = edge(a, b, double(x), double(y));
        auto const e1 = edge(b, c, double(x), double(y));
        auto const e2 = edge(c, a, double(x), double(y));
        auto const has_negative = e0 < -1e-9 or e1 < -1e-9 or e2 < -1e-9;
        auto const has_positive = e0 > 1e-9 or e1 > 1e-9 or e2 > 1e-9;
        if (not(has_negative and has_positive)) {
          fill_pixel(x, y);
        }
      }
    }
  };
  auto const draw_head = [&](bool at_end, GraphEdgeHead head, std::optional<std::size_t> node_index) {
    if (head == GraphEdgeHead::NONE) {
      return;
    }
    if (samples.size() < 2) {
      return;
    }
    auto const tip_point = at_end ? samples.back() : samples.front();
    auto const neighbor = at_end ? samples[samples.size() - 2] : samples[1];
    auto tangent = CurvePoint { tip_point.x - neighbor.x, tip_point.y - neighbor.y };
    auto const tangent_length = std::hypot(tangent.x, tangent.y);
    if (tangent_length <= 0.0) {
      return;
    }
    tangent.x /= tangent_length;
    tangent.y /= tangent_length;
    auto const tip = boundary_point(tip_point, tangent, node_index);
    auto const length = std::max(8.0, double(p.cell_width) * 0.75);
    if (head == GraphEdgeHead::CIRCLE) {
      auto const radius = std::max(2.0, length / 2.0);
      for (auto angle_step = 0; angle_step < 48; ++angle_step) {
        auto const angle = 2.0 * std::numbers::pi * double(angle_step) / 48.0;
        fill_pixel(int(std::lround(tip.x + radius * std::cos(angle))),
                   int(std::lround(tip.y + radius * std::sin(angle))));
      }
      return;
    }
    if (head == GraphEdgeHead::CROSS) {
      auto const half = std::max(2, int(length / 2));
      for (auto step = -half; step <= half; ++step) {
        fill_pixel(int(std::lround(tip.x + tangent.x * step - tangent.y * step)),
                   int(std::lround(tip.y + tangent.y * step + tangent.x * step)));
        fill_pixel(int(std::lround(tip.x + tangent.x * step + tangent.y * step)),
                   int(std::lround(tip.y + tangent.y * step - tangent.x * step)));
      }
      return;
    }
    auto const base = CurvePoint { tip.x - tangent.x * length, tip.y - tangent.y * length };
    auto const perpendicular = CurvePoint { -tangent.y, tangent.x };
    auto const half = length * 0.5;
    fill_triangle(tip, { base.x + perpendicular.x * half, base.y + perpendicular.y * half },
                  { base.x - perpendicular.x * half, base.y - perpendicular.y * half });
  };
  draw_head(true, edge.head, edge.target_node);
  draw_head(false, edge.tail, edge.source_node);
}

void draw_label_line_at(Graphics &g, GraphLabelLine const &line, int px, Color const &foreground,
                        Color const &ellipsis, Color const &background, Pixels const &p) {
  auto const py = line.position.y * p.cell_height;
  g.set_background_color(background);
  g.set_foreground_color(foreground);
  if (not line.elided.text.empty()) {
    g.draw_string(line.elided.text, px, py);
  }
  if (line.elided.truncated) {
    g.set_foreground_color(ellipsis);
    g.draw_char(Char { GRAPH_LABEL_ELLIPSIS }, px + (line.elided.width - 1) * p.cell_width, py);
  }
}

void draw_label_line(Graphics &g, GraphLabelLine const &line, Color const &foreground, Color const &ellipsis,
                     Color const &background, Pixels const &p) {
  draw_label_line_at(g, line, line.position.x * p.cell_width, foreground, ellipsis, background, p);
}

void paint_node_label(Graphics &g, GraphSceneNode const &node, bool expanded, Color const &foreground,
                      Color const &ellipsis, Color const &background, Pixels const &p) {
  auto const bounds = expanded ? graph_node_expanded_bounds(node) : node.bounds;
  auto const box = to_pixels(bounds, p);
  auto metrics = screen.get_text_metrics();
  for (auto const &line : graph_node_label_lines(node, expanded)) {
    auto px = line.position.x * p.cell_width;
    if (node.shape == GraphNodeShape::CIRCLE) {
      auto const width = metrics ? metrics->get_width(line.elided.text) : line.elided.width * p.cell_width;
      px = box.x + std::max(0, (box.width - width) / 2);
    }
    draw_label_line_at(g, line, px, foreground, ellipsis, background, p);
  }
}

void paint_selected_line(Graphics &g, GraphLabelLine const &line, Color const &background, Color const &foreground,
                         Pixels const &p) {
  if (line.elided.width <= 0) {
    return;
  }
  auto const px = line.position.x * p.cell_width;
  auto const py = line.position.y * p.cell_height;
  g.set_background_color(background);
  g.fill_rect(px, py, line.elided.width * p.cell_width, p.cell_height);
  draw_label_line(g, line, foreground, foreground, background, p);
}

void paint_clusters(Graphics &g, GraphScene const &scene, GraphViewUI::Colors const &colors, Pixels const &p) {
  for (auto const &cluster : scene.clusters) {
    if (cluster.bounds.width < 2 or cluster.bounds.height < 2) {
      continue;
    }
    auto const box = to_pixels(cluster.bounds, p);
    g.set_foreground_color(colors.cluster_border);
    g.set_background_color(std::nullopt);
    g.set_stroke(Stroke::HEAVY);
    g.draw_rect(box);
		    if (not cluster.label.empty()) {
		      auto const label = elide_label(cluster.label, std::max(0, cluster.bounds.width - 4));
		      auto const label_x = std::max(box.x + p.cell_width,
		                                    box.x + (box.width - label.width * p.cell_width) / 2);
		      auto const label_y = box.y + p.cell_height;
		      g.set_background_color(std::nullopt);
		      g.set_foreground_color(colors.cluster_foreground);
		      g.draw_string(label.text, label_x, label_y);
		    }
  }
}

}

void SixelGraphViewUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<GraphView const &>(*c);
  auto const scene = view.get_scene();
  if (not scene or view.get_width() <= 0 or view.get_height() <= 0) {
    return;
  }
  auto const colors = get_colors(view);
  auto const highlight = get_highlight_style(view);
  const auto p = get_pixels();

  for (auto const &cluster : scene->clusters) {
    if (cluster.bounds.width < 2 or cluster.bounds.height < 2) {
      continue;
    }
    set_solid(g, colors.cluster_background);
    g.fill_rect(to_pixels(cluster.bounds, p));
  }

  // Node fills go under the routes: an anchored edge reaches the shape's
  // outline inside the bounding box, so it must not be erased by the fill.
  for (auto i = std::size_t { 0 }; i < scene->nodes.size(); ++i) {
    auto const &node = scene->nodes[i];
    auto const look = node_look(view, node, i, colors, highlight);
    fill_node_shape(g, to_pixels(node.bounds, p), node.shape, look.background);
  }

  for (auto i = std::size_t { 0 }; i < scene->edges.size(); ++i) {
    auto const look = edge_look(view, scene->edges[i], i, colors, highlight);
    draw_route(g, *scene, scene->edges[i], look.color, look.stroke, p);
  }

  // The cluster borders sit over the edge strokes they cross; edge labels and
  // nodes are painted after them.
  paint_clusters(g, *scene, colors, p);

  for (auto i = std::size_t { 0 }; i < scene->edges.size(); ++i) {
    auto const &edge = scene->edges[i];
    if (edge.label.empty()) {
      continue;
    }
    auto const look = edge_look(view, edge, i, colors, highlight);
    auto const pill = to_pixels(graph_edge_label_bounds(edge), p);
    g.set_background_color(look.label_background);
    g.set_foreground_color(look.label_background);
    g.fill_rect(pill);
    for (auto const &line : graph_edge_label_lines(edge, false)) {
      draw_label_line(g, line, look.label_foreground, colors.ellipsis, look.label_background, p);
    }
  }

  for (auto i = std::size_t { 0 }; i < scene->nodes.size(); ++i) {
    auto const &node = scene->nodes[i];
    auto const look = node_look(view, node, i, colors, highlight);
    auto const box = to_pixels(node.bounds, p);
    g.set_foreground_color(look.border);
    g.set_background_color(look.background);
    g.set_stroke(look.border_stroke);
    draw_node_shape(g, box, node.shape, line_width(look.border_stroke));
    paint_node_label(g, node, false, look.foreground, colors.ellipsis, look.background, p);
  }

  for (auto const &selected : view.get_selected_labels()) {
    if (selected.kind == GraphView::LabelKind::NODE and selected.index < scene->nodes.size()) {
      for (auto const &line : graph_node_label_lines(scene->nodes[selected.index], false)) {
        paint_selected_line(g, line, colors.selection_background, colors.selection_foreground, p);
      }
    } else if (selected.kind == GraphView::LabelKind::EDGE and selected.index < scene->edges.size()) {
      auto const &edge = scene->edges[selected.index];
      auto const pill = to_pixels(graph_edge_label_bounds(edge), p);
      g.set_background_color(colors.selection_background);
      g.fill_rect(pill);
      for (auto const &line : graph_edge_label_lines(edge, false)) {
        draw_label_line(g, line, colors.selection_foreground, colors.selection_foreground, colors.selection_background, p);
      }
    }
  }

  auto const target = view.get_hover_target();
  auto const selected = view.is_label_selected(target);
  if (target.kind == GraphView::LabelKind::NODE and target.index < scene->nodes.size()) {
    auto const &node = scene->nodes[target.index];
    if (not graph_node_label_truncated(node)) {
      return;
    }
    auto const expanded = graph_node_expanded_bounds(node);
    auto const box = to_pixels(expanded, p);
    auto const background = selected ? colors.selection_background : colors.hover_background;
    auto const foreground = selected ? colors.selection_foreground : node_foreground_color(node, colors);
    auto const border = selected ? colors.selection_foreground : colors.hover_border;
    set_solid(g, background);
    g.fill_rect(box);
    g.set_foreground_color(border);
    g.set_background_color(background);
    g.set_stroke(Stroke::LIGHT);
    draw_node_shape(g, box, node.shape, 1);
    paint_node_label(g, node, true, foreground, selected ? foreground : colors.ellipsis, background, p);
  } else if (target.kind == GraphView::LabelKind::EDGE and target.index < scene->edges.size()) {
    auto const &edge = scene->edges[target.index];
    if (edge.label.empty() or not graph_edge_label_truncated(edge)) {
      return;
    }
    auto const expanded = graph_edge_label_expanded_bounds(edge);
    auto const pill = to_pixels(expanded, p);
    auto const background = selected ? colors.selection_background : colors.hover_background;
    auto const color = selected ? colors.selection_foreground : colors.node_foreground;
    g.set_background_color(background);
    g.fill_rect(pill);
    for (auto const &line : graph_edge_label_lines(edge, true)) {
      draw_label_line(g, line, color, selected ? color : colors.ellipsis, background, p);
    }
  }
}

}
