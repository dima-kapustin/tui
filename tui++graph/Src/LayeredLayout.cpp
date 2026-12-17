#include <tui++/graph/LayeredLayout.h>

#include "DagreLayout.h"
#include "LayeredLayoutDetail.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tui::graph {

namespace {

struct SizedNode {
  std::string label;
  int width = 0;
  int height = 0;
};

std::vector<SizedNode> size_nodes(Graph const &graph,
                                  LayoutOptions const &options) {
  auto const n = graph.get_nodes().size();
  auto sized = std::vector<SizedNode>(n);
  for (auto i = std::size_t{0}; i < n; ++i) {
    auto label = detail::display_label(graph, i);
    auto const lines = split_label_lines(label);
    auto const label_width =
        graph_label_width(label, options.max_node_label_width);
    sized[i].label = std::move(label);
    sized[i].width = std::max(1, label_width) + 2 * options.node_hpad + 2;
    sized[i].height = std::max(1, int(lines.size())) + 2;
    auto const shape = graph.get_nodes()[i].shape;
    // A cell is about twice as tall as it is wide, so a circle is two cells
    // wide per row; its full width carries the label.
    if (shape and *shape == GraphNodeShape::CIRCLE) {
      auto const rows = std::max(3, int(lines.size()) + 2);
      auto const fit_width = (label_width + 2) / 2;
      sized[i].height = std::max(rows, fit_width);
      sized[i].width = 2 * sized[i].height;
      continue;
    }
    // A diamond needs about half its width in rows to read as square.
    if (shape and *shape == GraphNodeShape::DIAMOND) {
      auto target = std::max(3, sized[i].width / 2);
      if (target % 2 == 0) {
        ++target;
      }
      sized[i].height = std::max(sized[i].height, target);
    }
    // Shapes whose outline meets a face at its midpoint need odd box
    // dimensions so a centre cell exists and the port lands on the point.
    if (shape and (sized[i].width % 2 == 0) and
        (*shape == GraphNodeShape::DIAMOND or
         *shape == GraphNodeShape::CYLINDER)) {
      ++sized[i].width;
    }
    if (shape and (sized[i].height % 2 == 0) and
        (*shape == GraphNodeShape::DIAMOND or
         *shape == GraphNodeShape::STADIUM or
         *shape == GraphNodeShape::HEXAGON)) {
      ++sized[i].height;
    }
  }
  return sized;
}

Point route_cell(detail::DagreRoute::Point const &point) {
  return { int(std::lround(point.x - 0.5)),
           int(std::lround(point.y - 0.5)) };
}

std::vector<Point> to_route_cells(detail::DagreRoute const &route) {
  auto points = std::vector<Point>{ };
  points.reserve(route.points.size());
  for (auto const &point : route.points) {
    auto const cell = route_cell(point);
    if (points.empty() or points.back() != cell) {
      points.push_back(cell);
    }
  }
  return points;
}

} // namespace

std::vector<Color> default_graph_palette() {
  return {
    Color{ uint8_t(0x5C), uint8_t(0x78), uint8_t(0xE2) },
    Color{ uint8_t(0x98), uint8_t(0x4E), uint8_t(0xA5) },
    Color{ uint8_t(0xAD), uint8_t(0x6E), uint8_t(0x26) },
    Color{ uint8_t(0xA3), uint8_t(0x49), uint8_t(0xAB) },
    Color{ uint8_t(0x3A), uint8_t(0x82), uint8_t(0xB7) },
    Color{ uint8_t(0x3F), uint8_t(0x7F), uint8_t(0x5F) },
    Color{ uint8_t(0x9C), uint8_t(0x4A), uint8_t(0x63) },
    Color{ uint8_t(0x3A), uint8_t(0x72), uint8_t(0x7B) },
  };
}

namespace {

struct LayoutResult {
  GraphPlacement placement;
  std::vector<SizedNode> sized;
  std::vector<detail::DagreRoute> routes;
};

LayoutResult compute_layout(Graph const &graph, LayoutOptions const &options) {
  auto result = LayoutResult{ };
  auto const n = graph.get_nodes().size();
  if (n == 0) {
    return result;
  }
  result.sized = size_nodes(graph, options);
  auto widths = std::vector<int>(n);
  auto heights = std::vector<int>(n);
  for (auto i = std::size_t{0}; i < n; ++i) {
    widths[i] = result.sized[i].width;
    heights[i] = result.sized[i].height;
  }
  auto dagre = detail::dagre_layout(graph, options, widths, heights);
  result.placement.nodes = std::move(dagre.nodes);
  result.placement.size = dagre.size;
  result.placement.ranks = std::move(dagre.ranks);
  result.placement.clusters = std::move(dagre.clusters);
  result.routes = std::move(dagre.routes);
  return result;
}

} // namespace

GraphPlacement
LayeredLayout::place(Graph const &graph,
                     LayoutOptions const &requested_options) const {
  auto const options = detail::normalized_options(requested_options);
  return compute_layout(graph, options).placement;
}

GraphScene LayeredLayout::layout(Graph const &graph,
                                 LayoutOptions const &requested_options) const {
  auto const options = detail::normalized_options(requested_options);
  auto result = compute_layout(graph, options);
  auto const n = result.placement.nodes.size();
  auto scene = GraphScene{ };
  scene.directed = graph.is_directed();
  if (n == 0) {
    return scene;
  }

  auto const &boxes = result.placement.nodes;
  auto const &sized = result.sized;

  for (auto i = std::size_t{0}; i < n; ++i) {
    scene.nodes.push_back(detail::make_scene_node(
        graph, options, i, boxes[i], sized[i].label));
  }
  for (auto const &placement_cluster : result.placement.clusters) {
    auto const &cluster = graph.get_clusters()[placement_cluster.cluster];
    auto scene_cluster = GraphSceneCluster{ };
    scene_cluster.bounds = placement_cluster.bounds;
    scene_cluster.label = cluster.label.empty() ? cluster.id : cluster.label;
    scene.clusters.push_back(std::move(scene_cluster));
  }

  auto const &edges = graph.get_edges();
  auto const default_head =
      graph.is_directed() ? GraphEdgeHead::ARROW : GraphEdgeHead::NONE;
  for (auto i = std::size_t{0}; i < edges.size(); ++i) {
    auto const &edge = edges[i];
    if (edge.from >= n or edge.to >= n) {
      continue;
    }
    auto scene_edge = GraphSceneEdge{ };
    if (edge.from == edge.to) {
      scene_edge.points = detail::self_loop_route(boxes[edge.from]);
    } else if (i < result.routes.size()) {
      scene_edge.points = to_route_cells(result.routes[i]);
    }
    if (scene_edge.points.size() < 2 and edge.from != edge.to) {
      auto const &from_box = boxes[edge.from];
      auto const &to_box = boxes[edge.to];
      scene_edge.points = {
        Point{ from_box.x + from_box.width / 2,
               from_box.y + from_box.height / 2 },
        Point{ to_box.x + to_box.width / 2, to_box.y + to_box.height / 2 },
      };
    }
    scene_edge.head = edge.head.value_or(default_head);
    scene_edge.tail = edge.tail.value_or(GraphEdgeHead::NONE);
    scene_edge.line = edge.line.value_or(GraphEdgeLine::SOLID);
    scene_edge.rounded = options.rounded_edges;
    scene_edge.curved = options.curved_edges;
    scene_edge.label = detail::flatten_edge_label(edge.label);
    scene_edge.label_max_width = options.max_edge_label_width;
    scene_edge.source_node = edge.from;
    scene_edge.target_node = edge.to;
    scene_edge.color = detail::scene_edge_color(graph, options, edge);
    if (not scene_edge.label.empty()) {
      auto const width =
          graph_label_width(scene_edge.label, scene_edge.label_max_width);
      auto const pill_width = width + 2 * GRAPH_EDGE_LABEL_PADDING;
      auto const has_anchor = i < result.routes.size() and
                              result.routes[i].has_label;
      if (has_anchor) {
        auto const &anchor = result.routes[i].label_anchor;
        auto const pill_left =
            int(std::lround(anchor.x - double(pill_width) / 2.0));
        auto const row = int(std::lround(anchor.y - 0.5));
        scene_edge.label_position = {
          std::max(0, pill_left) + GRAPH_EDGE_LABEL_PADDING,
          row,
        };
      } else if (scene_edge.points.size() >= 2) {
        auto best = std::size_t{0};
        auto best_length = -1;
        for (auto p = std::size_t{0}; p + 1 < scene_edge.points.size(); ++p) {
          auto const &a = scene_edge.points[p];
          auto const &b = scene_edge.points[p + 1];
          auto const length = std::abs(b.x - a.x) + std::abs(b.y - a.y);
          if (length > best_length) {
            best_length = length;
            best = p;
          }
        }
        auto const &a = scene_edge.points[best];
        auto const &b = scene_edge.points[best + 1];
        auto const mid = Point{ (a.x + b.x) / 2, (a.y + b.y) / 2 };
        auto const pill_left = std::max(0, mid.x - pill_width / 2);
        scene_edge.label_position = { pill_left + GRAPH_EDGE_LABEL_PADDING,
                                      mid.y };
      }
    }
    scene.edges.push_back(std::move(scene_edge));
  }

  auto right = 0;
  auto bottom = 0;
  for (auto const &node : scene.nodes) {
    right = std::max(right, node.bounds.right());
    bottom = std::max(bottom, node.bounds.bottom());
  }
  for (auto const &cluster : scene.clusters) {
    right = std::max(right, cluster.bounds.right());
    bottom = std::max(bottom, cluster.bounds.bottom());
  }
  for (auto const &edge : scene.edges) {
    for (auto const &point : edge.points) {
      right = std::max(right, point.x + 1);
      bottom = std::max(bottom, point.y + 1);
    }
    if (not edge.label.empty()) {
      auto const pill = graph_edge_label_bounds(edge);
      right = std::max(right, pill.right());
      bottom = std::max(bottom, pill.bottom());
    }
  }
  scene.size = Dimension{ std::max(1, right + 1), std::max(1, bottom + 1) };
  return scene;
}

} // namespace tui::graph
