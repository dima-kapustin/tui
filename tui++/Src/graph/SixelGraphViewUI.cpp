#include <tui++/graph/SixelGraphViewUI.h>

#include <tui++/Char.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/GraphView.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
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

void draw_route(Graphics &g, GraphSceneEdge const &edge, Color const &color, Stroke stroke, Pixels const &p) {
  if (edge.points.size() < 2) {
    return;
  }
  auto points = std::vector<Point> { };
  points.reserve(edge.points.size());
  for (auto const &cell : edge.points) {
    points.push_back(center_of(cell, p));
  }

  set_solid(g, color);
  g.set_stroke(stroke);

  auto direction = [](Point const &a, Point const &b) -> Point {
    return { (b.x > a.x) - (b.x < a.x), (b.y > a.y) - (b.y < a.y) };
  };

  auto const radius = std::max(2, std::min(p.cell_width, p.cell_height) / 2);

  auto draw_segment = [&](Point const &a, Point const &b) {
    if (a.y == b.y) {
      auto const left = std::min(a.x, b.x);
      auto const right = std::max(a.x, b.x);
      g.draw_hline(left, a.y, right - left + 1);
    } else if (a.x == b.x) {
      auto const top = std::min(a.y, b.y);
      auto const bottom = std::max(a.y, b.y);
      g.draw_vline(a.x, top, bottom - top + 1);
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

  if (edge.arrow) {
    auto const &tip_cell = edge.points.back();
    auto const &before_cell = edge.points[edge.points.size() - 2];
    auto const d = direction(before_cell, tip_cell);
    if (d.x != 0 or d.y != 0) {
      auto const base = center_of(tip_cell, p);
      auto const extra = stroke == Stroke::LIGHT or stroke == Stroke::DASHED ? 0 : 1;
      auto const length = std::max(4, (d.x != 0 ? p.cell_width : p.cell_height) / 2) + extra;
      auto const half = std::max(2, length / 2) + extra;
      auto const perpendicular = Point { -d.y, d.x };
      for (auto step = 0; step <= length; ++step) {
        auto const x = base.x + d.x * step;
        auto const y = base.y + d.y * step;
        auto const span = half * (length - step) / length;
        if (perpendicular.x != 0) {
          g.fill_rect(x - span, y, 2 * span + 1, 1);
        } else {
          g.fill_rect(x, y - span, 1, 2 * span + 1);
        }
      }
    }
  }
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

}

void SixelGraphViewUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<GraphView const &>(*c);
  auto const scene = view.get_scene();
  if (not scene or view.get_width() <= 0 or view.get_height() <= 0) {
    return;
  }
  auto const colors = get_colors(view);
  auto const highlight = get_highlight_style(view);
  auto const p = get_pixels();

  for (auto i = std::size_t { 0 }; i < scene->edges.size(); ++i) {
    auto const look = edge_look(view, scene->edges[i], i, colors, highlight);
    draw_route(g, scene->edges[i], look.color, look.stroke, p);
  }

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
    set_solid(g, look.background);
    g.fill_rect(box);
    g.set_foreground_color(look.border);
    g.set_background_color(look.background);
    g.set_stroke(look.border_stroke);
    if (node.rounded) {
      g.draw_rounded_rect(box);
    } else {
      g.draw_rect(box);
    }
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
    if (node.rounded) {
      g.draw_rounded_rect(box);
    } else {
      g.draw_rect(box);
    }
    paint_node_label(g, node, true, foreground, selected ? foreground : colors.ellipsis, background, p);
  } else if (target.kind == GraphView::LabelKind::EDGE and target.index < scene->edges.size()) {
    auto const &edge = scene->edges[target.index];
    if (edge.label.empty() or not graph_edge_label_truncated(edge)) {
      return;
    }
    auto const expanded = graph_edge_label_expanded_bounds(edge);
    auto const pill = to_pixels(expanded, p);
    auto const background = selected ? colors.selection_background : colors.hover_background;
    auto const color = selected ? colors.selection_foreground : edge_color(edge, colors);
    g.set_background_color(background);
    g.fill_rect(pill);
    for (auto const &line : graph_edge_label_lines(edge, true)) {
      draw_label_line(g, line, color, selected ? color : colors.ellipsis, background, p);
    }
  }
}

}
