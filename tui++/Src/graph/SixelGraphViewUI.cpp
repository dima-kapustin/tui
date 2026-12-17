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
  auto points = std::vector<Point> { };
  points.reserve(edge.points.size());
  for (auto const &cell : edge.points) {
    points.push_back(center_of(cell, p));
  }

  auto const dashed = edge.line == GraphEdgeLine::DASHED or edge.line == GraphEdgeLine::DOTTED;
  auto const thick = edge.line == GraphEdgeLine::THICK;
  auto const line_stroke = thick and stroke == Stroke::LIGHT ? Stroke::HEAVY : stroke;
  set_solid(g, color);
  g.set_stroke(line_stroke);

  auto direction = [](Point const &a, Point const &b) -> Point {
    return { (b.x > a.x) - (b.x < a.x), (b.y > a.y) - (b.y < a.y) };
  };

  auto start_anchor = std::optional<Point> { };
  auto end_anchor = std::optional<Point> { };
  if (edge.points.size() >= 2) {
    if (edge.source_node and *edge.source_node < scene.nodes.size()) {
      auto const &node = scene.nodes[*edge.source_node];
      if (adjacent_port_cell(edge.points.front(), node.bounds)) {
        start_anchor = shape_anchor(node.bounds, node.shape, points.front(), direction(points[1], points[0]), p);
      }
    }
    if (edge.target_node and *edge.target_node < scene.nodes.size()) {
      auto const &node = scene.nodes[*edge.target_node];
      if (adjacent_port_cell(edge.points.back(), node.bounds)) {
        end_anchor = shape_anchor(node.bounds, node.shape, points.back(), direction(points[points.size() - 2], points.back()), p);
      }
    }
    if (start_anchor) {
      points.front() = *start_anchor;
    }
    if (end_anchor) {
      points.back() = *end_anchor;
    }
  }

  auto const radius = std::max(2, std::min(p.cell_width, p.cell_height) / 2);

  auto draw_dashed = [&](bool horizontal, int from, int to, int fixed) {
    auto const dotted = edge.line == GraphEdgeLine::DOTTED;
    auto const dash = dotted ? std::max(2, p.cell_height / 10) : std::max(2, p.cell_width / 2);
    auto const gap = dotted ? std::max(2, p.cell_height / 6) : dash;
    for (auto at = from; at <= to; at += dash + gap) {
      auto const length = std::min(dash, to - at + 1);
      if (horizontal) {
        g.draw_hline(at, fixed, length);
      } else {
        g.draw_vline(fixed, at, length);
      }
    }
  };

  auto draw_segment = [&](Point const &a, Point const &b) {
    if (a.y == b.y) {
      auto const left = std::min(a.x, b.x);
      auto const right = std::max(a.x, b.x);
      if (dashed) {
        draw_dashed(true, left, right, a.y);
      } else {
        g.draw_hline(left, a.y, right - left + 1);
      }
    } else if (a.x == b.x) {
      auto const top = std::min(a.y, b.y);
      auto const bottom = std::max(a.y, b.y);
      if (dashed) {
        draw_dashed(false, top, bottom, a.x);
      } else {
        g.draw_vline(a.x, top, bottom - top + 1);
      }
    }
  };

  auto fill_arc = [&](Point const &center, double start, double finish, int arc_radius, int thickness) {
    auto const steps = std::max(2, arc_radius * 2);
    for (auto step = 0; step <= steps; ++step) {
      auto const angle = start + (finish - start) * double(step) / double(steps);
      auto const x = int(std::lround(double(center.x) + double(arc_radius) * std::cos(angle)));
      auto const y = int(std::lround(double(center.y) + double(arc_radius) * std::sin(angle)));
      if (thickness <= 1) {
        g.fill_rect(x, y, 1, 1);
      } else {
        g.fill_rect(x - thickness / 2, y - thickness / 2, thickness, thickness);
      }
    }
  };

  auto draw_arc = [&](Point const &corner, Point const &in, Point const &out) {
    auto const tangent_in = Point { corner.x - in.x * radius, corner.y - in.y * radius };
    auto const tangent_out = Point { corner.x + out.x * radius, corner.y + out.y * radius };
    auto const center = Point { tangent_in.x + out.x * radius, tangent_in.y + out.y * radius };
    auto const start = std::atan2(double(tangent_in.y - center.y), double(tangent_in.x - center.x));
    auto const finish = std::atan2(double(tangent_out.y - center.y), double(tangent_out.x - center.x));
    auto delta = finish - start;
    while (delta > std::numbers::pi) {
      delta -= 2 * std::numbers::pi;
    }
    while (delta < -std::numbers::pi) {
      delta += 2 * std::numbers::pi;
    }
    if (stroke == Stroke::DOUBLE) {
      fill_arc(center, start, start + delta, std::max(1, radius - 1), 1);
      fill_arc(center, start, start + delta, radius + 1, 1);
    } else {
      fill_arc(center, start, start + delta, radius, line_width(stroke));
    }
  };

  auto const count = points.size();
  for (auto i = std::size_t { 0 }; i + 1 < count; ++i) {
    if (points[i] == points[i + 1]) {
      continue;
    }
    auto const d = direction(points[i], points[i + 1]);
    auto const trim_start = edge.rounded and i > 0 and direction(points[i - 1], points[i]) != d;
    auto const trim_end = edge.rounded and i + 2 < count and direction(points[i + 1], points[i + 2]) != d;
    if (not edge.rounded or (not trim_start and not trim_end)) {
      draw_segment(points[i], points[i + 1]);
      continue;
    }
    auto const length = std::abs(points[i + 1].x - points[i].x) + std::abs(points[i + 1].y - points[i].y);
    auto const trim = (trim_start ? radius : 0) + (trim_end ? radius : 0);
    if (length <= trim) {
      continue;
    }
    auto const a = Point { points[i].x + d.x * (trim_start ? radius : 0),
                           points[i].y + d.y * (trim_start ? radius : 0) };
    auto const b = Point { points[i + 1].x - d.x * (trim_end ? radius : 0),
                           points[i + 1].y - d.y * (trim_end ? radius : 0) };
    draw_segment(a, b);
  }

  if (edge.rounded) {
    for (auto i = std::size_t { 1 }; i + 1 < count; ++i) {
      auto const incoming = direction(points[i - 1], points[i]);
      auto const outgoing = direction(points[i], points[i + 1]);
      if (incoming.x == outgoing.x and incoming.y == outgoing.y) {
        continue;
      }
      if (incoming.x == -outgoing.x and incoming.y == -outgoing.y) {
        continue;
      }
      draw_arc(points[i], incoming, outgoing);
    }
  }

  auto draw_head = [&](Point const &tip_cell, Point const &before_cell, GraphEdgeHead head, std::optional<Point> const &anchor) {
    if (head == GraphEdgeHead::NONE) {
      return;
    }
    auto const d = direction(before_cell, tip_cell);
    if (d.x == 0 and d.y == 0) {
      return;
    }
    auto const base = center_of(tip_cell, p);
    auto const extra = line_stroke == Stroke::LIGHT or line_stroke == Stroke::DASHED ? 0 : 1;
    auto const length = std::max(4, (d.x != 0 ? p.cell_width : p.cell_height) / 2) + extra;
    auto const perpendicular = Point { -d.y, d.x };
    if (head == GraphEdgeHead::CIRCLE) {
      auto const circle_radius = std::max(2, length / 2);
      for (auto step = 0; step <= circle_radius * 2; ++step) {
        auto const angle = 2.0 * std::numbers::pi * double(step) / double(circle_radius * 2);
        auto const x = int(std::lround(double(base.x) + double(circle_radius) * std::cos(angle)));
        auto const y = int(std::lround(double(base.y) + double(circle_radius) * std::sin(angle)));
        g.fill_rect(x, y, std::max(1, int(line_width(line_stroke))), std::max(1, int(line_width(line_stroke))));
      }
      return;
    }
    if (head == GraphEdgeHead::CROSS) {
      auto const half = std::max(2, length / 2);
      for (auto step = -half; step <= half; ++step) {
        auto const x = base.x + perpendicular.x * step;
        auto const y = base.y + perpendicular.y * step;
        g.fill_rect(x, y, 1, 1);
        g.fill_rect(base.x - perpendicular.x * step - d.x * step, base.y - perpendicular.y * step - d.y * step, 1, 1);
      }
      return;
    }
    auto const tip = anchor.value_or(Point { base.x + d.x * length, base.y + d.y * length });
    auto const dx = tip.x - base.x;
    auto const dy = tip.y - base.y;
    auto const total = std::max(1, std::abs(dx) + std::abs(dy));
    auto const half = std::max(2, length / 2) + extra;
    for (auto step = 0; step <= total; ++step) {
      auto const x = base.x + dx * step / total;
      auto const y = base.y + dy * step / total;
      auto const span = half * (total - step) / total;
      if (d.x != 0) {
        g.fill_rect(x, y - span, 1, 2 * span + 1);
      } else {
        g.fill_rect(x - span, y, 2 * span + 1, 1);
      }
    }
  };
  draw_head(edge.points.back(), edge.points[edge.points.size() - 2], edge.head, end_anchor);
  draw_head(edge.points.front(), edge.points[1], edge.tail, start_anchor);
}

void draw_label_line(Graphics &g, GraphLabelLine const &line, Color const &foreground, Color const &ellipsis,
                     Color const &background, Pixels const &p) {
  auto const px = line.position.x * p.cell_width;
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

void paint_node_label(Graphics &g, GraphSceneNode const &node, bool expanded, Color const &foreground,
                      Color const &ellipsis, Color const &background, Pixels const &p) {
  for (auto const &line : graph_node_label_lines(node, expanded)) {
    draw_label_line(g, line, foreground, ellipsis, background, p);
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
      auto const label_x = box.x + 2 * p.cell_width;
      auto const label_y = box.y + p.cell_height;
      g.set_background_color(colors.cluster_background);
      g.set_foreground_color(colors.cluster_foreground);
      g.fill_rect(label_x, label_y, label.width * p.cell_width, p.cell_height);
      if (not label.text.empty()) {
        g.draw_string(label.text, label_x, label_y);
      }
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
