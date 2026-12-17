#include "MermaidInternal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <utility>

namespace tui::mermaid::detail {

namespace {

struct MindNode {
  std::string text;
  DiagramBoxShape shape = DiagramBoxShape::ROUNDED;
  int depth = 0;
  int width = 0;
  int height = 2;
  int x = 0;
  int y = 0;
  int palette = 0;
  double angle = 0.0;
  std::vector<std::size_t> children;
};

// Strips the mermaid mindmap shape delimiters and `::icon(...)`/`:::class`
// suffixes; returns the shape the delimiters name.
DiagramBoxShape mindmap_label(std::string_view raw, std::string &text) {
  auto value = trim(raw);
  if (auto const suffix = value.find("::"); suffix != std::string_view::npos) {
    value = trim(value.substr(0, suffix));
  }
  struct Pair {
    std::string_view open;
    std::string_view close;
    DiagramBoxShape shape;
  };
  static constexpr Pair pairs[] = {
      { "((", "))", DiagramBoxShape::CIRCLE },
      { "))", "((", DiagramBoxShape::HEXAGON },
      { "{{", "}}", DiagramBoxShape::HEXAGON },
      { ")", "(", DiagramBoxShape::ROUNDED },
      { "[", "]", DiagramBoxShape::RECT },
      { "(", ")", DiagramBoxShape::ROUNDED },
  };
  for (auto const &pair : pairs) {
    if (not value.ends_with(pair.close)) {
      continue;
    }
    // The delimiters may follow an id (`root((mindmap))`): the text inside them
    // is what the node shows.
    auto const at = value.find(pair.open);
    if (at == std::string_view::npos) {
      continue;
    }
    auto const body_end = value.size() - pair.close.size();
    if (at + pair.open.size() > body_end) {
      continue;
    }
    text = render_label(value.substr(at + pair.open.size(), body_end - at - pair.open.size()));
    return pair.shape;
  }
  text = render_label(value);
  return DiagramBoxShape::ROUNDED;
}

} // namespace

std::optional<DiagramScene> parse_mindmap(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "mindmap") {
    return std::nullopt;
  }
  auto nodes = std::vector<MindNode> { };
  // The nesting stack: (indentation, node index); the top is the nearest
  // enclosing node of a line.
  auto stack = std::vector<std::pair<int, std::size_t>> { };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const raw = std::string_view(source.lines[line_index]);
    if (trim(raw).empty()) {
      continue;
    }
    auto indent = 0;
    auto pos = std::size_t { 0 };
    while (pos < raw.size() and (raw[pos] == ' ' or raw[pos] == '\t')) {
      indent += raw[pos] == '\t' ? 4 : 1;
      ++pos;
    }
    auto node = MindNode { };
    node.shape = mindmap_label(raw.substr(pos), node.text);
    if (node.text.empty()) {
      continue;
    }
    auto const index = nodes.size();
    if (nodes.empty()) {
      node.depth = 0;
    } else {
      while (not stack.empty() and stack.back().first >= indent) {
        stack.pop_back();
      }
      auto const parent = stack.empty() ? std::size_t { 0 } : stack.back().second;
      node.depth = nodes[parent].depth + 1;
      nodes[parent].children.push_back(index);
    }
    nodes.push_back(std::move(node));
    stack.emplace_back(indent, index);
  }
  if (nodes.empty()) {
    return std::nullopt;
  }
  auto const root = std::size_t { 0 };
  // Node sizes in cells: rounded boxes hold one line of text between a
  // two-cell horizontal margin; a circle is square in pixels, and one row is
  // two cells wide.
  for (auto &node : nodes) {
    auto const glyphs = std::max(1, graph_label_width(node.text, 0));
    if (node.shape == DiagramBoxShape::CIRCLE) {
      node.height = std::max(2, int(std::ceil(double(glyphs) * 0.7)));
      node.width = 2 * node.height;
    } else {
      node.width = std::max(4, glyphs + 4);
      node.height = 2;
    }
  }
  // Radial layout: rings around the root, one per depth, with angles fanned
  // around the parent's direction. A ring radius is measured in rows and
  // doubled horizontally so the rings stay round on the 1:2 cell.
  constexpr double FAN = 50.0 * std::numbers::pi / 180.0;
  auto const ring_radius = [](int depth) { return 6.5 + double(depth - 1) * 6.0; };
  nodes[root].x = 0;
  nodes[root].y = 0;
  nodes[root].palette = 0;
  auto const origin_x = double(nodes[root].width) / 2.0;
  auto const origin_y = double(nodes[root].height) / 2.0;
  auto const place = [&](std::size_t index, double angle) {
    auto &node = nodes[index];
    node.angle = angle;
    auto const radius = ring_radius(node.depth);
    node.x = int(std::lround(origin_x + 2.0 * radius * std::cos(angle) - double(node.width) / 2.0));
    node.y = int(std::lround(origin_y + radius * std::sin(angle) - double(node.height) / 2.0));
  };
  auto const branches = nodes[root].children.size();
  auto work = std::vector<std::size_t> { };
  for (auto k = std::size_t { 0 }; k < branches; ++k) {
    auto const child = nodes[root].children[k];
    nodes[child].palette = int((k + 1) % 8);
    place(child, std::numbers::pi / 2.0 + 2.0 * std::numbers::pi * double(k) / double(branches));
    work.push_back(child);
  }
  while (not work.empty()) {
    auto const index = work.back();
    work.pop_back();
    auto const &node = nodes[index];
    auto const count = int(node.children.size());
    for (auto i = 0; i < count; ++i) {
      auto const child = node.children[std::size_t(i)];
      nodes[child].palette = node.palette;
      place(child, node.angle + (double(i) - double(count - 1) / 2.0) * FAN);
      work.push_back(child);
    }
  }

  auto min_x = nodes[root].x;
  auto min_y = nodes[root].y;
  auto max_x = nodes[root].x + nodes[root].width;
  auto max_y = nodes[root].y + nodes[root].height;
  for (auto const &node : nodes) {
    min_x = std::min(min_x, node.x);
    min_y = std::min(min_y, node.y);
    max_x = std::max(max_x, node.x + node.width);
    max_y = std::max(max_y, node.y + node.height);
  }
  auto const title_rows = source.title.empty() ? 0 : 2;
  auto const shift_x = 1 - min_x;
  auto const shift_y = 1 + title_rows - min_y;
  auto const width = max_x - min_x + 2;
  auto scene = DiagramScene { };
  scene.palette = DiagramPalette::GRAPH;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, false, std::nullopt, 1.15, width, 2 });
  }
  for (auto const &node : nodes) {
    auto box = DiagramBox { };
    box.bounds = { node.x + shift_x, node.y + shift_y, node.width, node.height };
    box.shape = node.shape;
    box.text = node.text;
    box.palette = node.palette;
    box.border_stroke = Stroke::HEAVY;
    scene.boxes.push_back(std::move(box));
  }
  auto const center_of = [&](MindNode const &node) {
    return Point { int(std::lround(node.x + shift_x + double(node.width) / 2.0)),
                   int(std::lround(node.y + shift_y + double(node.height) / 2.0)) };
  };
  // Connectors run between box centres; the boxes paint after them and clip
  // the line at their border.
  for (auto const &node : nodes) {
    for (auto const child_index : node.children) {
      auto const &child = nodes[child_index];
      auto line = DiagramLine { };
      line.points = { center_of(node), center_of(child) };
      line.palette = child.palette;
      line.curved = true;
      scene.lines.push_back(std::move(line));
    }
  }
  scene.size = { width, max_y - min_y + 2 + title_rows };
  return scene;
}

}
