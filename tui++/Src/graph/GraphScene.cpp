#include <tui++/graph/GraphScene.h>

#include <tui++/util/utf-8.h>
#include <tui++/util/unicode.h>

#include <algorithm>
#include <utility>

namespace tui {

ElidedLabel elide_label(std::string_view text, int max_width) {
  auto width = label_glyph_width(text);
  if (max_width <= 0 or width <= max_width) {
    return { std::string(text), width, false };
  }

  auto const room = std::max(0, max_width - 1);
  auto used = 0;
  auto offset = std::size_t { 0 };
  auto prefix = std::string { };
  while (offset < text.size()) {
    auto const cluster = util::cluster_at(text, offset);
    if (cluster.length == 0) {
      break;
    }
    auto const part = text.substr(offset, cluster.length);
    auto const part_width = label_glyph_width(part);
    if (used + part_width > room) {
      break;
    }
    prefix.append(part);
    used += part_width;
    offset += cluster.length;
  }
  return { std::move(prefix), used + 1, true };
}

int label_glyph_width(std::string_view text) {
  return int(util::glyph_width(text));
}

std::vector<std::string_view> split_label_lines(std::string_view label) {
  auto lines = std::vector<std::string_view> { };
  auto start = std::size_t { 0 };
  while (true) {
    auto const end = label.find('\n', start);
    if (end == std::string_view::npos) {
      lines.push_back(label.substr(start));
      break;
    }
    lines.push_back(label.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

int graph_label_width(std::string_view label, int max_width) {
  auto width = 0;
  for (auto line : split_label_lines(label)) {
    width = std::max(width, elide_label(line, max_width).width);
  }
  return width;
}

bool graph_label_truncated(std::string_view label, int max_width) {
  for (auto line : split_label_lines(label)) {
    if (elide_label(line, max_width).truncated) {
      return true;
    }
  }
  return false;
}

bool graph_node_label_truncated(GraphSceneNode const &node) {
  return graph_label_truncated(node.label, node.label_max_width);
}

bool graph_edge_label_truncated(GraphSceneEdge const &edge) {
  return graph_label_truncated(edge.label, edge.label_max_width);
}

Rectangle graph_edge_label_bounds(GraphSceneEdge const &edge) {
  auto const displayed = elide_label(edge.label, edge.label_max_width);
  return { edge.label_position.x - GRAPH_EDGE_LABEL_PADDING, edge.label_position.y,
           displayed.width + 2 * GRAPH_EDGE_LABEL_PADDING, 1 };
}

Rectangle graph_node_expanded_bounds(GraphSceneNode const &node) {
  auto const displayed_width = graph_label_width(node.label, node.label_max_width);
  auto const full_width = graph_label_width(node.label, 0);
  auto const extra = std::max(0, full_width - displayed_width);
  auto bounds = node.bounds;
  bounds.x -= extra / 2;
  bounds.width += extra;
  return bounds;
}

Rectangle graph_edge_label_expanded_bounds(GraphSceneEdge const &edge) {
  auto const bounds = graph_edge_label_bounds(edge);
  auto const displayed_width = elide_label(edge.label, edge.label_max_width).width;
  auto const full_width = label_glyph_width(edge.label);
  auto const extra = std::max(0, full_width - displayed_width);
  return { bounds.x - extra / 2, bounds.y, bounds.width + extra, bounds.height };
}

std::vector<GraphLabelLine> graph_node_label_lines(GraphSceneNode const &node, bool expanded) {
  auto const bounds = expanded ? graph_node_expanded_bounds(node) : node.bounds;
  auto const inset = node.shape == GraphNodeShape::CIRCLE ? 0 : 1;
  auto const text_box = Rectangle { bounds.x + inset, bounds.y + 1,
                                    std::max(0, bounds.width - 2 * inset),
                                    std::max(0, bounds.height - 2) };
  auto const max_width = expanded ? 0 : node.label_max_width;
  auto const lines = split_label_lines(node.label);
  auto const start_y = text_box.y + std::max(0, (text_box.height - int(lines.size())) / 2);
  auto result = std::vector<GraphLabelLine> { };
  result.reserve(lines.size());
  for (auto i = std::size_t { 0 }; i < lines.size(); ++i) {
    auto elided = elide_label(lines[i], max_width);
    auto const x = text_box.x + std::max(0, (text_box.width - elided.width) / 2);
    result.push_back({ std::move(elided), { x, start_y + int(i) } });
  }
  return result;
}

std::vector<GraphLabelLine> graph_edge_label_lines(GraphSceneEdge const &edge, bool expanded) {
  if (edge.label.empty()) {
    return { };
  }
  auto const bounds = expanded ? graph_edge_label_expanded_bounds(edge) : graph_edge_label_bounds(edge);
  auto const text_box = Rectangle { bounds.x + GRAPH_EDGE_LABEL_PADDING, bounds.y,
                                    std::max(0, bounds.width - 2 * GRAPH_EDGE_LABEL_PADDING), bounds.height };
  auto elided = elide_label(edge.label, expanded ? 0 : edge.label_max_width);
  auto const x = text_box.x + std::max(0, (text_box.width - elided.width) / 2);
  return { { std::move(elided), { x, text_box.y } } };
}

}
