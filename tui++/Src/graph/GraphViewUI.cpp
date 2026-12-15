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
#include <cstdint>
#include <string>
#include <vector>

namespace tui::laf {

namespace {

constexpr std::uint8_t NORTH_BIT = 1;
constexpr std::uint8_t EAST_BIT = 2;
constexpr std::uint8_t SOUTH_BIT = 4;
constexpr std::uint8_t WEST_BIT = 8;

struct EdgeCell {
  std::uint8_t mask = 0;
  std::optional<Color> color;
  bool conflict = false;
  bool rounded = false;
  int arrow = -1; // 0 north, 1 east, 2 south, 3 west
  std::optional<Color> arrow_color;
};

Char edge_glyph(EdgeCell const &cell) {
  auto const mask = cell.mask;
  if (mask == 0) {
    return Char { ' ' };
  }
  if (mask == (NORTH_BIT | SOUTH_BIT)) {
    return Symbols::VERTICAL_LIGHT;
  }
  if (mask == (EAST_BIT | WEST_BIT)) {
    return Symbols::HORIZONTAL_LIGHT;
  }
  if (mask == (NORTH_BIT | EAST_BIT)) {
    return cell.rounded ? Symbols::UP_AND_RIGHT_ARC : Symbols::UP_AND_RIGHT_LIGHT;
  }
  if (mask == (NORTH_BIT | WEST_BIT)) {
    return cell.rounded ? Symbols::UP_AND_LEFT_ARC : Symbols::UP_AND_LEFT_LIGHT;
  }
  if (mask == (SOUTH_BIT | EAST_BIT)) {
    return cell.rounded ? Symbols::DOWN_AND_RIGHT_ARC : Symbols::DOWN_AND_RIGHT_LIGHT;
  }
  if (mask == (SOUTH_BIT | WEST_BIT)) {
    return cell.rounded ? Symbols::DOWN_AND_LEFT_ARC : Symbols::DOWN_AND_LEFT_LIGHT;
  }
  if (mask == (NORTH_BIT | EAST_BIT | SOUTH_BIT)) {
    return Symbols::T_LEFT_LIGHT;
  }
  if (mask == (NORTH_BIT | SOUTH_BIT | WEST_BIT)) {
    return Symbols::T_RIGHT_LIGHT;
  }
  if (mask == (NORTH_BIT | EAST_BIT | WEST_BIT)) {
    return Symbols::T_UP_LIGHT;
  }
  if (mask == (EAST_BIT | SOUTH_BIT | WEST_BIT)) {
    return Symbols::T_DOWN_LIGHT;
  }
  if (mask == (NORTH_BIT | EAST_BIT | SOUTH_BIT | WEST_BIT)) {
    return Symbols::CROSS_LIGHT;
  }
  if (mask & (NORTH_BIT | SOUTH_BIT)) {
    return Symbols::VERTICAL_LIGHT;
  }
  return Symbols::HORIZONTAL_LIGHT;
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
                   Color const &color, bool rounded) {
  if (x < 0 or y < 0 or x >= width or y >= height) {
    return;
  }
  auto &cell = grid[std::size_t(y) * std::size_t(width) + std::size_t(x)];
  if (not cell.color) {
    cell.color = color;
  } else if (*cell.color != color) {
    cell.conflict = true;
  }
  cell.mask |= mask;
  cell.rounded = cell.rounded or rounded;
}

void rasterize_edge(std::vector<EdgeCell> &grid, int width, int height, GraphSceneEdge const &edge, Color const &color) {
  if (edge.points.size() < 2) {
    return;
  }
  for (auto i = std::size_t { 0 }; i + 1 < edge.points.size(); ++i) {
    auto const &a = edge.points[i];
    auto const &b = edge.points[i + 1];
    if (a.x != b.x and a.y != b.y) {
      continue;
    }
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
      add_edge_cell(grid, width, height, x, y, mask, color, edge.rounded);
    }
  }
  if (edge.arrow and edge.points.size() >= 2) {
    auto const &last = edge.points.back();
    auto const &before = edge.points[edge.points.size() - 2];
    if (last.x >= 0 and last.y >= 0 and last.x < width and last.y < height) {
      auto &cell = grid[std::size_t(last.y) * std::size_t(width) + std::size_t(last.x)];
      cell.arrow = direction_index(last.x - before.x, last.y - before.y);
      cell.arrow_color = color;
    }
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

void paint_edge(Graphics &g, GraphSceneEdge const &edge, GraphViewUI::Colors const &colors) {
  auto const color = edge.color.value_or(colors.edge);
  if (edge.label.empty()) {
    return;
  }
  auto const pill = graph_edge_label_bounds(edge);
  g.set_background_color(colors.edge_label_background);
  g.fill_rect(pill);
  for (auto const &line : graph_edge_label_lines(edge, false)) {
    draw_label_line(g, line, color, colors.ellipsis, colors.edge_label_background);
  }
}

void paint_node(Graphics &g, GraphSceneNode const &node, GraphViewUI::Colors const &colors) {
  auto const border = node.border_color.value_or(colors.node_border);
  auto const background = node.background_color.value_or(colors.node_background);
  auto const foreground = node.foreground_color.value_or(colors.node_foreground);
  g.set_background_color(background);
  g.set_foreground_color(border);
  g.set_stroke(Stroke::LIGHT);
  g.fill_rect(node.bounds);
  if (node.rounded) {
    g.draw_rounded_rect(node.bounds);
  } else {
    g.draw_rect(node.bounds);
  }
  paint_node_label(g, node, false, foreground, colors.ellipsis, background);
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
    if (node.rounded) {
      g.draw_rounded_rect(expanded);
    } else {
      g.draw_rect(expanded);
    }
    paint_node_label(g, node, true, foreground, selected ? foreground : colors.ellipsis, background);
  } else if (target.kind == GraphView::LabelKind::EDGE and target.index < scene->edges.size()) {
    auto const &edge = scene->edges[target.index];
    if (edge.label.empty() or not graph_edge_label_truncated(edge)) {
      return;
    }
    auto const expanded = graph_edge_label_expanded_bounds(edge);
    auto const background = selected ? colors.selection_background : colors.hover_background;
    auto const color = selected ? colors.selection_foreground : edge.color.value_or(colors.edge);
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
  return { background, foreground, node_border, node_background, node_foreground, edge, edge_overlap, ellipsis,
           hover_background, hover_border, edge_label_background, selection_background, selection_foreground };
}

Color GraphViewUI::node_border_color(GraphSceneNode const &node, Colors const &colors) {
  return node.border_color.value_or(colors.node_border);
}

Color GraphViewUI::node_background_color(GraphSceneNode const &node, Colors const &colors) {
  return node.background_color.value_or(colors.node_background);
}

Color GraphViewUI::node_foreground_color(GraphSceneNode const &node, Colors const &colors) {
  return node.foreground_color.value_or(colors.node_foreground);
}

Color GraphViewUI::edge_color(GraphSceneEdge const &edge, Colors const &colors) {
  return edge.color.value_or(colors.edge);
}

void GraphViewUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<GraphView const &>(*c);
  auto const scene = view.get_scene();
  if (not scene or view.get_width() <= 0 or view.get_height() <= 0) {
    return;
  }
  auto const colors = get_colors(view);
  auto const width = scene->size.width;
  auto const height = scene->size.height;
  auto grid = std::vector<EdgeCell> { };
  if (width > 0 and height > 0) {
    grid.resize(std::size_t(width) * std::size_t(height));
    for (auto const &edge : scene->edges) {
      rasterize_edge(grid, width, height, edge, edge_color(edge, colors));
    }
  }

  g.set_background_color(colors.background);
  for (auto y = 0; y < height; ++y) {
    for (auto x = 0; x < width; ++x) {
      auto const &cell = grid[std::size_t(y) * std::size_t(width) + std::size_t(x)];
      if (cell.arrow >= 0) {
        g.set_foreground_color(cell.arrow_color.value_or(cell.color.value_or(colors.edge)));
        g.draw_char(arrow_glyph(cell.arrow), x, y);
        continue;
      }
      if (cell.mask == 0) {
        continue;
      }
      g.set_foreground_color(cell.conflict ? colors.edge_overlap : cell.color.value_or(colors.edge));

      g.draw_char(edge_glyph(cell), x, y);
    }
  }

  for (auto const &edge : scene->edges) {
    paint_edge(g, edge, colors);
  }
  for (auto const &node : scene->nodes) {
    paint_node(g, node, colors);
  }
  paint_selection(g, view, colors);
  paint_hover(g, view, colors);
}

}
