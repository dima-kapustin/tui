#include <tui++/graph/GraphViewUI.h>

#include <tui++/Char.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/GraphView.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace tui::laf {

namespace {

constexpr std::uint8_t NORTH_BIT = 1;
constexpr std::uint8_t EAST_BIT = 2;
constexpr std::uint8_t SOUTH_BIT = 4;
constexpr std::uint8_t WEST_BIT = 8;

Stroke text_stroke(Stroke stroke) {
  switch (stroke) {
  case Stroke::HEAVY:
  case Stroke::BOLD:
    return Stroke::HEAVY;
  case Stroke::DOUBLE:
    return Stroke::DOUBLE;
  default:
    return Stroke::LIGHT;
  }
}

Color blend(Color const &base, Color const &accent, double amount) {
  auto const mix = [amount](uint8_t a, uint8_t b) {
    return uint8_t(std::lround(double(a) * (1.0 - amount) + double(b) * amount));
  };
  return Color { mix(base.red(), accent.red()), mix(base.green(), accent.green()), mix(base.blue(), accent.blue()) };
}

int stroke_rank(Stroke stroke) {
  switch (stroke) {
  case Stroke::DOUBLE:
    return 3;
  case Stroke::HEAVY:
  case Stroke::BOLD:
    return 2;
  case Stroke::DASHED:
    return 1;
  case Stroke::LIGHT:
    return 0;
  }
  return 0;
}

struct EdgeCell {
  std::uint8_t mask = 0;
  std::optional<Color> color;
  bool conflict = false;
  bool rounded = false;
  Stroke stroke = Stroke::LIGHT;
  GraphEdgeLine line = GraphEdgeLine::SOLID;
  bool highlighted = false;
  int arrow = -1; // 0 north, 1 east, 2 south, 3 west
  GraphEdgeHead head = GraphEdgeHead::ARROW;
  std::optional<Color> arrow_color;
};

Char vertical_glyph(Stroke stroke) {
  switch (stroke) {
  case Stroke::HEAVY:
    return Symbols::VERTICAL_HEAVY;
  case Stroke::DOUBLE:
    return Symbols::VERTICAL_DOUBLE;
  default:
    return Symbols::VERTICAL_LIGHT;
  }
}

Char horizontal_glyph(Stroke stroke) {
  switch (stroke) {
  case Stroke::HEAVY:
    return Symbols::HORIZONTAL_HEAVY;
  case Stroke::DOUBLE:
    return Symbols::HORIZONTAL_DOUBLE;
  default:
    return Symbols::HORIZONTAL_LIGHT;
  }
}

// A straight edge cell of a dashed or dotted edge: Unicode has no dashed
// corners or junctions, so only the straight runs carry the dash glyphs.
Char dashed_horizontal_glyph(Stroke stroke, GraphEdgeLine line) {
  auto const heavy = stroke == Stroke::HEAVY or stroke == Stroke::BOLD;
  if (line == GraphEdgeLine::DOTTED) {
    return heavy ? Symbols::HORIZONTAL_HEAVY_TRIPLE_DASH : Symbols::HORIZONTAL_LIGHT_TRIPLE_DASH;
  }
  return heavy ? Symbols::HORIZONTAL_HEAVY_DOUBLE_DASH : Symbols::HORIZONTAL_LIGHT_DOUBLE_DASH;
}

Char dashed_vertical_glyph(Stroke stroke, GraphEdgeLine line) {
  auto const heavy = stroke == Stroke::HEAVY or stroke == Stroke::BOLD;
  if (line == GraphEdgeLine::DOTTED) {
    return heavy ? Symbols::VERTICAL_HEAVY_TRIPLE_DASH : Symbols::VERTICAL_LIGHT_TRIPLE_DASH;
  }
  return heavy ? Symbols::VERTICAL_HEAVY_DOUBLE_DASH : Symbols::VERTICAL_LIGHT_DOUBLE_DASH;
}

Char corner_glyph(std::uint8_t mask, Stroke stroke, bool rounded) {
  if (rounded) {
    if (mask == (NORTH_BIT | EAST_BIT)) {
      return Symbols::UP_AND_RIGHT_ARC;
    }
    if (mask == (NORTH_BIT | WEST_BIT)) {
      return Symbols::UP_AND_LEFT_ARC;
    }
    if (mask == (SOUTH_BIT | EAST_BIT)) {
      return Symbols::DOWN_AND_RIGHT_ARC;
    }
    return Symbols::DOWN_AND_LEFT_ARC;
  }
  switch (stroke) {
  case Stroke::HEAVY:
    if (mask == (NORTH_BIT | EAST_BIT)) {
      return Symbols::UP_AND_RIGHT_HEAVY;
    }
    if (mask == (NORTH_BIT | WEST_BIT)) {
      return Symbols::UP_AND_LEFT_HEAVY;
    }
    if (mask == (SOUTH_BIT | EAST_BIT)) {
      return Symbols::DOWN_AND_RIGHT_HEAVY;
    }
    return Symbols::DOWN_AND_LEFT_HEAVY;
  case Stroke::DOUBLE:
    if (mask == (NORTH_BIT | EAST_BIT)) {
      return Symbols::UP_AND_RIGHT_DOUBLE;
    }
    if (mask == (NORTH_BIT | WEST_BIT)) {
      return Symbols::UP_AND_LEFT_DOUBLE;
    }
    if (mask == (SOUTH_BIT | EAST_BIT)) {
      return Symbols::DOWN_AND_RIGHT_DOUBLE;
    }
    return Symbols::DOWN_AND_LEFT_DOUBLE;
  default:
    if (mask == (NORTH_BIT | EAST_BIT)) {
      return Symbols::UP_AND_RIGHT_LIGHT;
    }
    if (mask == (NORTH_BIT | WEST_BIT)) {
      return Symbols::UP_AND_LEFT_LIGHT;
    }
    if (mask == (SOUTH_BIT | EAST_BIT)) {
      return Symbols::DOWN_AND_RIGHT_LIGHT;
    }
    return Symbols::DOWN_AND_LEFT_LIGHT;
  }
}

Char tee_glyph(std::uint8_t mask, Stroke stroke) {
  switch (stroke) {
  case Stroke::HEAVY:
    if (mask == (NORTH_BIT | EAST_BIT | SOUTH_BIT)) {
      return Symbols::T_LEFT_HEAVY;
    }
    if (mask == (NORTH_BIT | SOUTH_BIT | WEST_BIT)) {
      return Symbols::T_RIGHT_HEAVY;
    }
    if (mask == (NORTH_BIT | EAST_BIT | WEST_BIT)) {
      return Symbols::T_UP_HEAVY;
    }
    return Symbols::T_DOWN_HEAVY;
  case Stroke::DOUBLE:
    if (mask == (NORTH_BIT | EAST_BIT | SOUTH_BIT)) {
      return Symbols::T_LEFT_DOUBLE;
    }
    if (mask == (NORTH_BIT | SOUTH_BIT | WEST_BIT)) {
      return Symbols::T_RIGHT_DOUBLE;
    }
    if (mask == (NORTH_BIT | EAST_BIT | WEST_BIT)) {
      return Symbols::T_UP_DOUBLE;
    }
    return Symbols::T_DOWN_DOUBLE;
  default:
    if (mask == (NORTH_BIT | EAST_BIT | SOUTH_BIT)) {
      return Symbols::T_LEFT_LIGHT;
    }
    if (mask == (NORTH_BIT | SOUTH_BIT | WEST_BIT)) {
      return Symbols::T_RIGHT_LIGHT;
    }
    if (mask == (NORTH_BIT | EAST_BIT | WEST_BIT)) {
      return Symbols::T_UP_LIGHT;
    }
    return Symbols::T_DOWN_LIGHT;
  }
}

Char cross_glyph(Stroke stroke) {
  switch (stroke) {
  case Stroke::HEAVY:
    return Symbols::CROSS_HEAVY;
  case Stroke::DOUBLE:
    return Symbols::CROSS_DOUBLE;
  default:
    return Symbols::CROSS_LIGHT;
  }
}

Char edge_glyph(EdgeCell const &cell) {
  auto const mask = cell.mask;
  if (mask == 0) {
    return Char { ' ' };
  }
  auto const dashed = cell.line == GraphEdgeLine::DASHED or cell.line == GraphEdgeLine::DOTTED;
  if (mask == (NORTH_BIT | SOUTH_BIT)) {
    return dashed and cell.stroke != Stroke::DOUBLE ? dashed_vertical_glyph(cell.stroke, cell.line) : vertical_glyph(cell.stroke);
  }
  if (mask == (EAST_BIT | WEST_BIT)) {
    return dashed and cell.stroke != Stroke::DOUBLE ? dashed_horizontal_glyph(cell.stroke, cell.line) : horizontal_glyph(cell.stroke);
  }
  if (mask == (NORTH_BIT | EAST_BIT) or mask == (NORTH_BIT | WEST_BIT) or
      mask == (SOUTH_BIT | EAST_BIT) or mask == (SOUTH_BIT | WEST_BIT)) {
    return corner_glyph(mask, cell.stroke, cell.rounded);
  }
  if (mask == (NORTH_BIT | EAST_BIT | SOUTH_BIT) or mask == (NORTH_BIT | SOUTH_BIT | WEST_BIT) or
      mask == (NORTH_BIT | EAST_BIT | WEST_BIT) or mask == (EAST_BIT | SOUTH_BIT | WEST_BIT)) {
    return tee_glyph(mask, cell.stroke);
  }
  if (mask == (NORTH_BIT | EAST_BIT | SOUTH_BIT | WEST_BIT)) {
    return cross_glyph(cell.stroke);
  }
  if (mask & (NORTH_BIT | SOUTH_BIT)) {
    return vertical_glyph(cell.stroke);
  }
  return horizontal_glyph(cell.stroke);
}

Char arrow_glyph(int direction) {
  switch (direction) {
  case 0:
    return Symbols::ARROW_UP;
  case 1:
    return Symbols::ARROW_RIGHT;
  case 2:
    return Symbols::ARROW_DOWN;
  case 3:
    return Symbols::ARROW_LEFT;
  default:
    return Char { ' ' };
  }
}

Char head_glyph(int direction, GraphEdgeHead head) {
  if (head == GraphEdgeHead::CIRCLE) {
    return Symbols::CIRCLE_WHITE;
  }
  if (head == GraphEdgeHead::CROSS) {
    return Symbols::MULTIPLICATION_SIGN;
  }
  return arrow_glyph(direction);
}

int direction_index(int dx, int dy) {
  if (dx > 0) {
    return 1;
  }
  if (dx < 0) {
    return 3;
  }
  if (dy > 0) {
    return 2;
  }
  return 0;
}

void add_edge_cell(std::vector<EdgeCell> &grid, int width, int height, int x, int y, std::uint8_t mask,
                   Color const &color, bool rounded, Stroke stroke, GraphEdgeLine line, bool highlighted) {
  if (x < 0 or y < 0 or x >= width or y >= height) {
    return;
  }
  auto &cell = grid[std::size_t(y) * std::size_t(width) + std::size_t(x)];
  if (cell.mask == 0) {
    cell.color = color;
    cell.stroke = stroke;
    cell.line = line;
    cell.highlighted = highlighted;
    cell.conflict = false;
  } else if (highlighted != cell.highlighted) {
    if (highlighted) {
      cell.color = color;
      cell.stroke = stroke;
      cell.highlighted = true;
      cell.conflict = false;
    }
  } else if (stroke_rank(stroke) > stroke_rank(cell.stroke)) {
    cell.color = color;
    cell.stroke = stroke;
    cell.conflict = false;
  } else if (stroke_rank(stroke) == stroke_rank(cell.stroke)) {
    if (cell.color and *cell.color != color) {
      cell.conflict = true;
    }
  }
  cell.mask |= mask;
  cell.rounded = cell.rounded or rounded;
}

void rasterize_edge(std::vector<EdgeCell> &grid, int width, int height, GraphSceneEdge const &edge,
                    GraphViewUI::EdgeLook const &look) {
  if (edge.points.size() < 2 or edge.line == GraphEdgeLine::INVISIBLE) {
    return;
  }
  auto const stroke = text_stroke(edge.line == GraphEdgeLine::THICK ? Stroke::HEAVY : look.stroke);
  // Cells cannot bend a line, so a curved edge shows the rounded corner glyphs
  // along its orthogonal route.
  auto const rounded = edge.rounded or edge.curved;
  auto const place_head = [&](Point const &cell_point, Point const &before, GraphEdgeHead head) {
    if (head == GraphEdgeHead::NONE or cell_point.x < 0 or cell_point.y < 0 or cell_point.x >= width or cell_point.y >= height) {
      return;
    }
    auto &cell = grid[std::size_t(cell_point.y) * std::size_t(width) + std::size_t(cell_point.x)];
    cell.arrow = direction_index(cell_point.x - before.x, cell_point.y - before.y);
    cell.head = head;
    cell.arrow_color = look.color;
  };
  auto const axis_aligned = [&] {
    for (auto i = std::size_t { 1 }; i < edge.points.size(); ++i) {
      auto const &a = edge.points[i - 1];
      auto const &b = edge.points[i];
      if (a.x != b.x and a.y != b.y) {
        return false;
      }
    }
    return true;
  }();
  if (axis_aligned) {
    for (auto i = std::size_t { 0 }; i + 1 < edge.points.size(); ++i) {
      auto const &a = edge.points[i];
      auto const &b = edge.points[i + 1];
      if (a == b) {
        continue;
      }
      auto const dx = (b.x > a.x) - (b.x < a.x);
      auto const dy = (b.y > a.y) - (b.y < a.y);
      auto const length = std::abs(b.x - a.x) + std::abs(b.y - a.y);
      for (auto step = 0; step <= length; ++step) {
        auto const x = a.x + dx * step;
        auto const y = a.y + dy * step;
        auto mask = std::uint8_t { 0 };
        if (step > 0) {
          mask |= dx > 0 ? WEST_BIT : dx < 0 ? EAST_BIT : dy > 0 ? NORTH_BIT : SOUTH_BIT;
        }
        if (step < length) {
          mask |= dx > 0 ? EAST_BIT : dx < 0 ? WEST_BIT : dy > 0 ? SOUTH_BIT : NORTH_BIT;
        }
        add_edge_cell(grid, width, height, x, y, mask, look.color, rounded, stroke, edge.line, look.highlighted);
      }
    }
    place_head(edge.points.back(), edge.points[edge.points.size() - 2], edge.head);
    place_head(edge.points.front(), edge.points[1], edge.tail);
    return;
  }

  // A sloped or curved route is sampled in cell space and walked as a
  // 4-connected cell chain so the text grid can spell it with corner glyphs.
  struct Sample {
    double x = 0.0;
    double y = 0.0;
  };
  auto samples = std::vector<Sample> { };
  auto add_line = [&](Sample const &from, Sample const &to) {
    auto const length = std::hypot(to.x - from.x, to.y - from.y);
    auto const steps = std::max(1, int(std::ceil(length * 2.0)));
    for (auto step = 1; step <= steps; ++step) {
      auto const t = double(step) / double(steps);
      samples.push_back({ from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t });
    }
  };
  auto add_cubic = [&](Sample const &from, Sample const &c1, Sample const &c2, Sample const &end) {
    auto const length = std::hypot(c1.x - from.x, c1.y - from.y) + std::hypot(c2.x - c1.x, c2.y - c1.y) +
                        std::hypot(end.x - c2.x, end.y - c2.y);
    auto const steps = std::max(8, int(std::ceil(length * 2.0)));
    for (auto step = 1; step <= steps; ++step) {
      auto const t = double(step) / double(steps);
      auto const u = 1.0 - t;
      samples.push_back({ u * u * u * from.x + 3.0 * u * u * t * c1.x + 3.0 * u * t * t * c2.x + t * t * t * end.x,
                          u * u * u * from.y + 3.0 * u * u * t * c1.y + 3.0 * u * t * t * c2.y + t * t * t * end.y });
    }
  };
  auto const points = [&] {
    auto result = std::vector<Sample> { };
    result.reserve(edge.points.size());
    for (auto const &point : edge.points) {
      result.push_back({ double(point.x), double(point.y) });
    }
    return result;
  }();
  samples.push_back(points.front());
  if (edge.curved and points.size() > 2) {
    auto const &p0 = points[0];
    auto const &p1 = points[1];
    add_line(samples.back(), { (5.0 * p0.x + p1.x) / 6.0, (5.0 * p0.y + p1.y) / 6.0 });
    for (auto i = std::size_t { 1 }; i + 1 < points.size(); ++i) {
      auto const &previous = points[i - 1];
      auto const &current = points[i];
      auto const &next = points[i + 1];
      add_cubic(samples.back(),
                { (2.0 * previous.x + current.x) / 3.0, (2.0 * previous.y + current.y) / 3.0 },
                { (previous.x + 2.0 * current.x) / 3.0, (previous.y + 2.0 * current.y) / 3.0 },
                { (previous.x + 4.0 * current.x + next.x) / 6.0, (previous.y + 4.0 * current.y + next.y) / 6.0 });
    }
    auto const &previous = points[points.size() - 2];
    auto const &current = points[points.size() - 1];
    add_cubic(samples.back(),
              { (2.0 * previous.x + current.x) / 3.0, (2.0 * previous.y + current.y) / 3.0 },
              { (previous.x + 2.0 * current.x) / 3.0, (previous.y + 2.0 * current.y) / 3.0 },
              { (previous.x + 5.0 * current.x) / 6.0, (previous.y + 5.0 * current.y) / 6.0 });
    add_line(samples.back(), current);
  } else {
    for (auto i = std::size_t { 1 }; i < points.size(); ++i) {
      add_line(points[i - 1], points[i]);
    }
  }
  auto cells = std::vector<Point> { };
  auto const push_cell = [&](Point cell) {
    if (cells.empty() or cells.back() != cell) {
      cells.push_back(cell);
    }
  };
  auto current = Point { int(std::lround(samples.front().x)), int(std::lround(samples.front().y)) };
  push_cell(current);
  for (auto i = std::size_t { 1 }; i < samples.size(); ++i) {
    auto const target = Point { int(std::lround(samples[i].x)), int(std::lround(samples[i].y)) };
    auto diagonal_turn = false;
    while (current != target) {
      auto const dx = target.x - current.x;
      auto const dy = target.y - current.y;
      if (dx != 0 and (dy == 0 or (std::abs(dx) > std::abs(dy) or (std::abs(dx) == std::abs(dy) and diagonal_turn)))) {
        current.x += dx > 0 ? 1 : -1;
      } else if (dy != 0) {
        current.y += dy > 0 ? 1 : -1;
      } else {
        break;
      }
      if (std::abs(dx) == std::abs(dy)) {
        diagonal_turn = not diagonal_turn;
      }
      push_cell(current);
    }
  }
  auto const bit_toward = [](Point const &from, Point const &to) -> std::uint8_t {
    if (to.x > from.x) {
      return EAST_BIT;
    }
    if (to.x < from.x) {
      return WEST_BIT;
    }
    if (to.y > from.y) {
      return SOUTH_BIT;
    }
    return NORTH_BIT;
  };
  for (auto i = std::size_t { 0 }; i < cells.size(); ++i) {
    auto mask = std::uint8_t { 0 };
    if (i > 0) {
      mask |= bit_toward(cells[i], cells[i - 1]);
    }
    if (i + 1 < cells.size()) {
      mask |= bit_toward(cells[i], cells[i + 1]);
    }
    add_edge_cell(grid, width, height, cells[i].x, cells[i].y, mask, look.color, rounded, stroke, edge.line, look.highlighted);
  }
  if (cells.size() >= 2) {
    place_head(cells.back(), cells[cells.size() - 2], edge.head);
    place_head(cells.front(), cells[1], edge.tail);
  }
}

// Draws one rendered label line, appending the ellipsis cell in its own color
// when the line was shortened.
void draw_label_line(Graphics &g, GraphLabelLine const &line, Color const &foreground, Color const &ellipsis,
                     Color const &background) {
  auto const &elided = line.elided;
  g.set_background_color(background);
  g.set_foreground_color(foreground);
  if (not elided.text.empty()) {
    g.draw_string(elided.text, line.position.x, line.position.y);
  }
  if (elided.truncated) {
    g.set_foreground_color(ellipsis);
    g.draw_char(Char { GRAPH_LABEL_ELLIPSIS }, line.position.x + elided.width - 1, line.position.y);
  }
}

void paint_node_label(Graphics &g, GraphSceneNode const &node, bool expanded, Color const &foreground,
                      Color const &ellipsis, Color const &background) {
  for (auto const &line : graph_node_label_lines(node, expanded)) {
    draw_label_line(g, line, foreground, ellipsis, background);
  }
}

void paint_edge(Graphics &g, GraphSceneEdge const &edge, GraphViewUI::EdgeLook const &look, GraphViewUI::Colors const &colors) {
  if (edge.label.empty()) {
    return;
  }
  auto const pill = graph_edge_label_bounds(edge);
  g.set_background_color(look.label_background);
  g.fill_rect(pill);
  for (auto const &line : graph_edge_label_lines(edge, false)) {
    draw_label_line(g, line, look.label_foreground, colors.ellipsis, look.label_background);
  }
}

// Paints a node outline after the box is filled: the shapes the text backend
// can spell in cells replace the square corners with slanted or rounded ones;
// the sixel delegate draws the true polygons.
void draw_node_outline(Graphics &g, Rectangle const &bounds, GraphNodeShape shape) {
  switch (shape) {
  case GraphNodeShape::ROUNDED:
  case GraphNodeShape::CIRCLE:
  case GraphNodeShape::STADIUM:
  case GraphNodeShape::CYLINDER:
    g.draw_rounded_rect(bounds);
    return;
  default:
    break;
  }
  g.draw_rect(bounds);
  if (bounds.width < 2 or bounds.height < 2) {
    return;
  }
  auto corner = [&](int x, int y, char32_t glyph) {
    g.draw_char(Char { glyph }, x, y);
  };
  auto const left = bounds.x;
  auto const right = bounds.x + bounds.width - 1;
  auto const top = bounds.y;
  auto const bottom = bounds.y + bounds.height - 1;
  switch (shape) {
  case GraphNodeShape::DIAMOND:
  case GraphNodeShape::HEXAGON:
    corner(left, top, U'╱');
    corner(right, top, U'╲');
    corner(left, bottom, U'╲');
    corner(right, bottom, U'╱');
    return;
  case GraphNodeShape::PARALLELOGRAM:
    corner(left, top, U'╱');
    corner(right, bottom, U'╱');
    return;
  default:
    return;
  }
}

void paint_node(Graphics &g, GraphSceneNode const &node, GraphViewUI::NodeLook const &look, GraphViewUI::Colors const &colors) {
  g.set_background_color(look.background);
  g.set_foreground_color(look.border);
  g.set_stroke(text_stroke(look.border_stroke));
  g.fill_rect(node.bounds);
  draw_node_outline(g, node.bounds, node.shape);
  paint_node_label(g, node, false, look.foreground, colors.ellipsis, look.background);
}

void paint_clusters(Graphics &g, GraphScene const &scene, GraphViewUI::Colors const &colors) {
  for (auto const &cluster : scene.clusters) {
    if (cluster.bounds.width < 2 or cluster.bounds.height < 2) {
      continue;
    }
    g.set_foreground_color(colors.cluster_border);
    g.set_stroke(Stroke::LIGHT);
    g.draw_rect(cluster.bounds);
    if (not cluster.label.empty()) {
      auto const label = elide_label(cluster.label, std::max(0, cluster.bounds.width - 4));
      g.set_background_color(colors.cluster_background);
      g.set_foreground_color(colors.cluster_foreground);
      auto const label_x = std::max(cluster.bounds.x + 1,
                                   cluster.bounds.x + (cluster.bounds.width - label.width) / 2);
      g.draw_string(label.text, label_x, cluster.bounds.y + 1);
    }
  }
}

void paint_selection(Graphics &g, GraphView const &view, GraphViewUI::Colors const &colors) {
  auto const scene = view.get_scene();
  if (not scene) {
    return;
  }
  auto const paint_line = [&](GraphLabelLine const &line) {
    if (line.elided.width <= 0) {
      return;
    }
    g.set_background_color(colors.selection_background);
    g.fill_rect(line.position.x, line.position.y, line.elided.width, 1);
    draw_label_line(g, line, colors.selection_foreground, colors.selection_foreground, colors.selection_background);
  };
  for (auto const &target : view.get_selected_labels()) {
    if (target.kind == GraphView::LabelKind::NODE and target.index < scene->nodes.size()) {
      for (auto const &line : graph_node_label_lines(scene->nodes[target.index], false)) {
        paint_line(line);
      }
    } else if (target.kind == GraphView::LabelKind::EDGE and target.index < scene->edges.size()) {
      auto const &edge = scene->edges[target.index];
      auto const pill = graph_edge_label_bounds(edge);
      g.set_background_color(colors.selection_background);
      g.fill_rect(pill);
      for (auto const &line : graph_edge_label_lines(edge, false)) {
        paint_line(line);
      }
    }
  }
}

void paint_hover(Graphics &g, GraphView const &view, GraphViewUI::Colors const &colors) {
  auto const scene = view.get_scene();
  if (not scene) {
    return;
  }
  auto const target = view.get_hover_target();
  auto const selected = view.is_label_selected(target);
  if (target.kind == GraphView::LabelKind::NODE and target.index < scene->nodes.size()) {
    auto const &node = scene->nodes[target.index];
    if (not graph_node_label_truncated(node)) {
      return;
    }
    auto const expanded = graph_node_expanded_bounds(node);
    auto const background = selected ? colors.selection_background : colors.hover_background;
    auto const foreground = selected ? colors.selection_foreground : node.foreground_color.value_or(colors.node_foreground);
    auto const border = selected ? colors.selection_foreground : colors.hover_border;
    g.set_background_color(background);
    g.set_foreground_color(border);
    g.set_stroke(Stroke::LIGHT);
    g.fill_rect(expanded);
    draw_node_outline(g, expanded, node.shape);
    paint_node_label(g, node, true, foreground, selected ? foreground : colors.ellipsis, background);
  } else if (target.kind == GraphView::LabelKind::EDGE and target.index < scene->edges.size()) {
    auto const &edge = scene->edges[target.index];
    if (edge.label.empty() or not graph_edge_label_truncated(edge)) {
      return;
    }
    auto const expanded = graph_edge_label_expanded_bounds(edge);
    auto const background = selected ? colors.selection_background : colors.hover_background;
    auto const color = selected ? colors.selection_foreground : colors.node_foreground;
    g.set_background_color(background);
    g.fill_rect(expanded);
    for (auto const &line : graph_edge_label_lines(edge, true)) {
      draw_label_line(g, line, color, selected ? color : colors.ellipsis, background);
    }
  }
}

}

void GraphViewUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "GraphView.BackgroundColor", "GraphView.ForegroundColor");
}

std::optional<Dimension> GraphViewUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<GraphView const &>(*c);
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return std::nullopt;
  }
  auto const cw = std::max(1, metrics->get_char_width('M'));
  auto const ch = std::max(1, metrics->get_line_height());
  auto const scene = view.get_scene();
  if (not scene) {
    return Dimension { 0, 0 };
  }
  return Dimension { scene->size.width * cw, scene->size.height * ch };
}

GraphViewUI::Colors GraphViewUI::get_colors(Component const &c) const {
  auto const background = c.get_background_color().value_or(Color { 0, 0, 0 });
  auto const foreground = c.get_foreground_color().value_or(Color { 255, 255, 255 });
  auto const node_border = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Node.BorderColor").value_or(foreground);
  auto const node_background = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Node.BackgroundColor").value_or(background);
  auto const node_foreground = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Node.ForegroundColor").value_or(foreground);
  auto const edge = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Edge.Color").value_or(foreground);
  auto const edge_overlap = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Edge.OverlapColor").value_or(edge);
  auto const ellipsis = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.EllipsisColor").value_or(foreground);
  auto const hover_background = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Hover.BackgroundColor").value_or(foreground);
  auto const hover_border = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Hover.BorderColor").value_or(ellipsis);
  auto const edge_label_background =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Edge.LabelBackgroundColor").value_or(background);
  auto const selection_background =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.SelectionBackgroundColor").value_or(background);
  auto const selection_foreground =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.SelectionForegroundColor").value_or(foreground);
  auto const cluster_background =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Cluster.BackgroundColor").value_or(background);
  auto const cluster_border =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Cluster.BorderColor").value_or(edge);
  auto const cluster_foreground =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Cluster.ForegroundColor").value_or(foreground);
  auto palette = std::array<std::optional<Color>, 8> { };
  for (auto i = std::size_t { 0 }; i < palette.size(); ++i) {
    palette[i] = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.PaletteColor" + std::to_string(i + 1));
  }
  return { background, foreground, node_border, node_background, node_foreground, edge, edge_overlap, ellipsis,
           hover_background, hover_border, edge_label_background, selection_background, selection_foreground, palette,
           cluster_background, cluster_border, cluster_foreground };
}

GraphHighlightStyle GraphViewUI::get_highlight_style(Component const &c) const {
  auto const &view = static_cast<GraphView const &>(c);
  if (auto const &style = view.get_highlight_style()) {
    return *style;
  }
  auto style = GraphHighlightStyle { };
  if (auto parsed = parse_stroke(LookAndFeel::get<std::string>(&c, "GraphView.Highlight.Node.BorderStroke", std::string("DOUBLE")))) {
    style.node_border_stroke = *parsed;
  }
  if (auto parsed = parse_stroke(LookAndFeel::get<std::string>(&c, "GraphView.Highlight.Edge.Stroke", std::string("HEAVY")))) {
    style.edge_stroke = *parsed;
  }
  style.node_border_color = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Highlight.Node.BorderColor");
  style.node_background_color = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Highlight.Node.BackgroundColor");
  style.node_foreground_color = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Highlight.Node.ForegroundColor");
  style.edge_color = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Highlight.Edge.Color");
  style.edge_label_background_color =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Highlight.Edge.LabelBackgroundColor");
  style.edge_label_foreground_color =
      LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Highlight.Edge.LabelForegroundColor");
  style.dim_unhighlighted = LookAndFeel::get<bool>(&c, "GraphView.Highlight.DimUnhighlighted", false);
  style.dim_color = LookAndFeel::get<std::optional<Color>>(&c, "GraphView.Highlight.DimColor").value_or(GRAY_COLOR);
  return style;
}

Color GraphViewUI::node_border_color(GraphSceneNode const &node, Colors const &colors) {
  if (node.border_color) {
    return *node.border_color;
  }
  if (node.palette >= 0) {
    return colors.palette[std::size_t(node.palette) % colors.palette.size()].value_or(colors.node_border);
  }
  return colors.node_border;
}

Color GraphViewUI::node_background_color(GraphSceneNode const &node, Colors const &colors) {
  if (node.background_color) {
    return *node.background_color;
  }
  if (node.palette >= 0) {
    auto const accent = colors.palette[std::size_t(node.palette) % colors.palette.size()].value_or(colors.node_border);
    return blend(colors.background, accent, 0.15);
  }
  return colors.node_background;
}

Color GraphViewUI::node_foreground_color(GraphSceneNode const &node, Colors const &colors) {
  return node.foreground_color.value_or(colors.node_foreground);
}

Color GraphViewUI::edge_color(GraphSceneEdge const &edge, Colors const &colors) {
  return edge.color.value_or(colors.edge);
}

GraphViewUI::NodeLook GraphViewUI::node_look(GraphView const &view, GraphSceneNode const &node, std::size_t index,
                                              Colors const &colors, GraphHighlightStyle const &highlight) const {
  auto const border_stroke = node.palette >= 0 ? Stroke::HEAVY : Stroke::LIGHT;
  auto look = NodeLook { border_stroke, node_border_color(node, colors), node_background_color(node, colors),
                        node_foreground_color(node, colors) };
  if (view.is_node_highlighted(index)) {
    look.border_stroke = highlight.node_border_stroke;
    look.border = highlight.node_border_color.value_or(look.border);
    look.background = highlight.node_background_color.value_or(look.background);
    look.foreground = highlight.node_foreground_color.value_or(look.foreground);
  } else if (not view.get_highlight().empty() and highlight.dim_unhighlighted) {
    look.border = highlight.dim_color;
    look.foreground = highlight.dim_color;
  }
  return look;
}

GraphViewUI::EdgeLook GraphViewUI::edge_look(GraphView const &view, GraphSceneEdge const &edge, std::size_t index,
                                              Colors const &colors, GraphHighlightStyle const &highlight) const {
  auto const base_color = edge_color(edge, colors);
  auto look = EdgeLook { Stroke::LIGHT, base_color, colors.edge_label_background, colors.node_foreground };
  if (view.get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, index }) {
    look.stroke = Stroke::HEAVY;
    look.color = colors.hover_border;
    look.label_background = colors.hover_background;
    look.label_foreground = colors.hover_border;
    look.highlighted = true;
    return look;
  }
  if (view.is_edge_highlighted(index)) {
    look.stroke = highlight.edge_stroke;
    look.color = highlight.edge_color.value_or(look.color);
    look.label_background = highlight.edge_label_background_color.value_or(look.label_background);
    look.label_foreground = highlight.edge_label_foreground_color.value_or(look.color);
    look.highlighted = true;
  } else if (not view.get_highlight().empty() and highlight.dim_unhighlighted) {
    look.color = highlight.dim_color;
    look.label_foreground = highlight.dim_color;
    look.dimmed = true;
  }
  return look;
}

void GraphViewUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<GraphView const &>(*c);
  auto const scene = view.get_scene();
  if (not scene or view.get_width() <= 0 or view.get_height() <= 0) {
    return;
  }
  auto const colors = get_colors(view);
  auto const highlight = get_highlight_style(view);
  auto const width = scene->size.width;
  auto const height = scene->size.height;
  auto grid = std::vector<EdgeCell> { };
  if (width > 0 and height > 0) {
    grid.resize(std::size_t(width) * std::size_t(height));
    for (auto i = std::size_t { 0 }; i < scene->edges.size(); ++i) {
      rasterize_edge(grid, width, height, scene->edges[i], edge_look(view, scene->edges[i], i, colors, highlight));
    }
  }

  for (auto const &cluster : scene->clusters) {
    if (cluster.bounds.width < 2 or cluster.bounds.height < 2) {
      continue;
    }
    g.set_background_color(colors.cluster_background);
    g.fill_rect(cluster.bounds);
  }
  auto const cell_background = [&](int x, int y) {
    for (auto const &cluster : scene->clusters) {
      if (cluster.bounds.width >= 2 and cluster.bounds.height >= 2 and cluster.bounds.contains(x, y)) {
        return colors.cluster_background;
      }
    }
    return colors.background;
  };
  g.set_background_color(colors.background);
  for (auto y = 0; y < height; ++y) {
    for (auto x = 0; x < width; ++x) {
      auto const &cell = grid[std::size_t(y) * std::size_t(width) + std::size_t(x)];
      if (cell.arrow >= 0) {
        g.set_background_color(cell_background(x, y));
        g.set_foreground_color(cell.arrow_color.value_or(cell.color.value_or(colors.edge)));
        g.draw_char(head_glyph(cell.arrow, cell.head), x, y);
        continue;
      }
      if (cell.mask == 0) {
        continue;
      }
      g.set_background_color(cell_background(x, y));
      g.set_foreground_color(cell.conflict ? colors.edge_overlap : cell.color.value_or(colors.edge));

      g.draw_char(edge_glyph(cell), x, y);
    }
  }

  // The cluster borders sit over the edge cells they share a cell with, so an
  // edge leaving a subgraph reads as crossing its boundary.
  paint_clusters(g, *scene, colors);
  for (auto i = std::size_t { 0 }; i < scene->edges.size(); ++i) {
    paint_edge(g, scene->edges[i], edge_look(view, scene->edges[i], i, colors, highlight), colors);
  }
  for (auto i = std::size_t { 0 }; i < scene->nodes.size(); ++i) {
    paint_node(g, scene->nodes[i], node_look(view, scene->nodes[i], i, colors, highlight), colors);
  }
  paint_selection(g, view, colors);
  paint_hover(g, view, colors);
}

}
