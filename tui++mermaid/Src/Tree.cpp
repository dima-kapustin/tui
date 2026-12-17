#include "MermaidInternal.h"

#include <algorithm>
#include <cctype>

namespace tui::mermaid::detail {

namespace {

struct MindNode {
  std::string text;
  DiagramBoxShape shape = DiagramBoxShape::RECT;
  int depth = 0;
  int x = 0;
  int y = 0;
  int width = 0;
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
  return DiagramBoxShape::RECT;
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
  for (auto &node : nodes) {
    node.width = std::max(4, graph_label_width(node.text, 0) + 4);
  }
  auto max_depth = 0;
  for (auto const &node : nodes) {
    max_depth = std::max(max_depth, node.depth);
  }
  auto level_width = std::vector<int>(std::size_t(max_depth + 1), 0);
  for (auto const &node : nodes) {
    level_width[std::size_t(node.depth)] = std::max(level_width[std::size_t(node.depth)], node.width);
  }
  auto level_x = std::vector<int>(level_width.size(), 0);
  for (auto depth = 1; depth < int(level_x.size()); ++depth) {
    level_x[std::size_t(depth)] = level_x[std::size_t(depth - 1)] + level_width[std::size_t(depth - 1)] + 4;
  }
  auto cursor = 0;
  auto work = std::vector<std::pair<std::size_t, bool>> { { root, false } };
  while (not work.empty()) {
    auto const [index, expanded] = work.back();
    work.pop_back();
    auto &node = nodes[index];
    node.x = level_x[std::size_t(node.depth)];
    if (node.children.empty()) {
      node.y = cursor;
      cursor += 4;
      continue;
    }
    if (not expanded) {
      work.push_back({ index, true });
      for (auto it = node.children.rbegin(); it != node.children.rend(); ++it) {
        work.push_back({ *it, false });
      }
      continue;
    }
    node.y = (nodes[node.children.front()].y + nodes[node.children.back()].y) / 2;
  }

  auto scene = DiagramScene { };
  auto const top = source.title.empty() ? 0 : 1;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
  }
  auto max_right = 0;
  auto max_bottom = 0;
  for (auto const &node : nodes) {
    auto box = DiagramBox { };
    box.bounds = { node.x, top + node.y, node.width, 3 };
    box.shape = node.shape;
    box.text = node.text;
    scene.boxes.push_back(std::move(box));
    max_right = std::max(max_right, node.x + node.width);
    max_bottom = std::max(max_bottom, top + node.y + 3);
    for (auto child_index : node.children) {
      auto const &child = nodes[child_index];
      auto const from = Point { node.x + node.width - 1, top + node.y + 1 };
      auto const to = Point { child.x, top + child.y + 1 };
      auto const elbow = (from.x + to.x) / 2;
      auto line = DiagramLine { };
      if (elbow > from.x and elbow < to.x) {
        line.points = { from, { elbow, from.y }, { elbow, to.y }, { to } };
      } else {
        line.points = { from, { from.x, to.y }, { to } };
      }
      scene.lines.push_back(std::move(line));
    }
  }
  scene.size = { max_right + 1, max_bottom + 1 };
  return scene;
}

}
