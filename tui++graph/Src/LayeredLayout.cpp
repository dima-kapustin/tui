#include <tui++/graph/LayeredLayout.h>

#include <tui++/graph/EdgeRouter.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <limits>
#include <queue>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::graph {

namespace {

enum Face {
  FACE_NORTH = 0,
  FACE_EAST = 1,
  FACE_SOUTH = 2,
  FACE_WEST = 3,
};

struct Endpoint {
  std::size_t edge = 0;
  bool source = true;
  std::size_t node = 0;
  Face face = FACE_SOUTH;
  int key = 0;
};

struct SizedNode {
  std::string label;
  int width = 0;
  int height = 0;
};

std::string display_label(Graph const &graph, std::size_t index) {
  auto const &node = graph.get_nodes()[index];
  return node.label.empty() ? node.id : node.label;
}

bool is_horizontal_face(Face face) {
  return face == FACE_NORTH or face == FACE_SOUTH;
}

int face_direction(Face face) {
  switch (face) {
  case FACE_NORTH:
    return 0;
  case FACE_EAST:
    return 1;
  case FACE_SOUTH:
    return 2;
  case FACE_WEST:
    return 3;
  }
  return 0;
}

std::string flatten_edge_label(std::string_view label) {
  auto result = std::string(label);
  std::replace(result.begin(), result.end(), '\n', ' ');
  return result;
}

int center_x(Rectangle const &box) {
  return box.x + box.width / 2;
}

int center_y(Rectangle const &box) {
  return box.y + box.height / 2;
}

std::vector<std::size_t> initial_ranks(Graph const &graph) {
  auto const n = graph.get_nodes().size();
  auto ranks = std::vector<std::size_t>(n, 0);
  if (n == 0) {
    return ranks;
  }
  auto const &edges = graph.get_edges();
  if (graph.is_directed()) {
    auto adjacency = std::vector<std::vector<std::pair<std::size_t, std::size_t>>>(n);
    for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
      auto const &edge = edges[i];
      if (edge.from != edge.to and edge.from < n and edge.to < n) {
        adjacency[edge.from].push_back({ edge.to, i });
      }
    }
    auto reversed = std::vector<bool>(edges.size(), false);
    auto state = std::vector<std::uint8_t>(n, 0);
    auto dfs = [&](auto &&self, std::size_t node) -> void {
      state[node] = 1;
      for (auto const &[next, edge_index] : adjacency[node]) {
        if (state[next] == 1) {
          reversed[edge_index] = true;
        } else if (state[next] == 0) {
          self(self, next);
        }
      }
      state[node] = 2;
    };
    for (auto i = std::size_t { 0 }; i < n; ++i) {
      if (state[i] == 0) {
        dfs(dfs, i);
      }
    }

    auto layering_edges = std::vector<std::vector<std::size_t>>(n);
    auto indegree = std::vector<int>(n, 0);
    for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
      auto const &edge = edges[i];
      if (edge.from == edge.to or edge.from >= n or edge.to >= n) {
        continue;
      }
      auto from = reversed[i] ? edge.to : edge.from;
      auto to = reversed[i] ? edge.from : edge.to;
      layering_edges[from].push_back(to);
      ++indegree[to];
    }
    auto ready = std::queue<std::size_t> { };
    for (auto i = std::size_t { 0 }; i < n; ++i) {
      if (indegree[i] == 0) {
        ready.push(i);
      }
    }
    while (not ready.empty()) {
      auto const current = ready.front();
      ready.pop();
      for (auto next : layering_edges[current]) {
        ranks[next] = std::max(ranks[next], ranks[current] + 1);
        if (--indegree[next] == 0) {
          ready.push(next);
        }
      }
    }
    return ranks;
  }

  auto adjacency = std::vector<std::vector<std::size_t>>(n);
  for (auto const &edge : edges) {
    if (edge.from == edge.to or edge.from >= n or edge.to >= n) {
      continue;
    }
    adjacency[edge.from].push_back(edge.to);
    adjacency[edge.to].push_back(edge.from);
  }
  auto visited = std::vector<bool>(n, false);
  for (auto root = std::size_t { 0 }; root < n; ++root) {
    if (visited[root]) {
      continue;
    }
    visited[root] = true;
    ranks[root] = 0;
    auto queue = std::queue<std::size_t> { };
    queue.push(root);
    while (not queue.empty()) {
      auto const current = queue.front();
      queue.pop();
      for (auto next : adjacency[current]) {
        if (not visited[next]) {
          visited[next] = true;
          ranks[next] = ranks[current] + 1;
          queue.push(next);
        }
      }
    }
  }
  return ranks;
}

std::vector<std::vector<std::size_t>> order_layers(Graph const &graph, std::vector<std::size_t> const &ranks) {
  auto max_rank = std::size_t { 0 };
  for (auto rank : ranks) {
    max_rank = std::max(max_rank, rank);
  }
  auto layers = std::vector<std::vector<std::size_t>>(max_rank + 1);
  for (auto i = std::size_t { 0 }; i < ranks.size(); ++i) {
    layers[ranks[i]].push_back(i);
  }
  auto neighbors = std::vector<std::vector<std::size_t>>(ranks.size());
  for (auto const &edge : graph.get_edges()) {
    if (edge.from == edge.to or edge.from >= ranks.size() or edge.to >= ranks.size()) {
      continue;
    }
    neighbors[edge.from].push_back(edge.to);
    neighbors[edge.to].push_back(edge.from);
  }

  auto position = std::vector<int>(ranks.size(), 0);
  auto refresh_positions = [&] {
    for (auto const &layer : layers) {
      for (auto i = std::size_t { 0 }; i < layer.size(); ++i) {
        position[layer[i]] = int(i);
      }
    }
  };
  refresh_positions();

  auto reorder = [&](std::vector<std::size_t> &layer, std::size_t neighbor_rank) {
    auto keys = std::vector<std::pair<double, std::size_t>> { };
    keys.reserve(layer.size());
    for (auto node : layer) {
      auto sum = 0.0;
      auto count = 0;
      for (auto other : neighbors[node]) {
        if (ranks[other] == neighbor_rank) {
          sum += double(position[other]);
          ++count;
        }
      }
      auto const barycenter = count > 0 ? sum / double(count) : double(position[node]);
      keys.push_back({ barycenter, node });
    }
    std::stable_sort(keys.begin(), keys.end(), [&](auto const &a, auto const &b) {
      if (a.first != b.first) {
        return a.first < b.first;
      }
      if (position[a.second] != position[b.second]) {
        return position[a.second] < position[b.second];
      }
      return a.second < b.second;
    });
    auto sorted = std::vector<std::size_t> { };
    sorted.reserve(layer.size());
    for (auto const &[barycenter, node] : keys) {
      (void)barycenter;
      sorted.push_back(node);
    }
    layer = std::move(sorted);
    for (auto i = std::size_t { 0 }; i < layer.size(); ++i) {
      position[layer[i]] = int(i);
    }
  };

  for (auto iteration = 0; iteration < 4; ++iteration) {
    for (auto rank = std::size_t { 1 }; rank < layers.size(); ++rank) {
      reorder(layers[rank], rank - 1);
    }
    for (auto rank = layers.size(); rank-- > 1;) {
      reorder(layers[rank - 1], rank);
    }
  }
  return layers;
}

std::pair<Face, Face> faces_for(Graph const &graph, LayoutOptions const &options, std::size_t from, std::size_t to,
                                std::vector<std::size_t> const &ranks, std::vector<Rectangle> const &boxes) {
  auto const rank_from = ranks[from];
  auto const rank_to = ranks[to];
  if (options.flow == FlowDirection::DOWN) {
    if (rank_to > rank_from) {
      return { FACE_SOUTH, FACE_NORTH };
    }
    if (rank_to < rank_from) {
      return { FACE_NORTH, FACE_SOUTH };
    }
    if (center_x(boxes[to]) >= center_x(boxes[from])) {
      return { FACE_EAST, FACE_WEST };
    }
    return { FACE_WEST, FACE_EAST };
  }
  if (rank_to > rank_from) {
    return { FACE_EAST, FACE_WEST };
  }
  if (rank_to < rank_from) {
    return { FACE_WEST, FACE_EAST };
  }
  if (center_y(boxes[to]) >= center_y(boxes[from])) {
    return { FACE_SOUTH, FACE_NORTH };
  }
  return { FACE_NORTH, FACE_SOUTH };
}

void assign_ports(Graph const &graph, LayoutOptions const &options, std::vector<std::size_t> const &ranks,
                  std::vector<Rectangle> const &boxes, std::vector<Point> &starts, std::vector<Point> &ends) {
  auto const n = graph.get_nodes().size();
  auto requests = std::vector<std::array<std::vector<Endpoint>, 4>>(n);
  auto const &edges = graph.get_edges();
  for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
    auto const &edge = edges[i];
    if (edge.from == edge.to or edge.from >= n or edge.to >= n) {
      continue;
    }
    auto const [source_face, target_face] = faces_for(graph, options, edge.from, edge.to, ranks, boxes);
    auto const source_key = is_horizontal_face(source_face) ? center_x(boxes[edge.to]) : center_y(boxes[edge.to]);
    auto const target_key = is_horizontal_face(target_face) ? center_x(boxes[edge.from]) : center_y(boxes[edge.from]);
    requests[edge.from][source_face].push_back({ i, true, edge.from, source_face, source_key });
    requests[edge.to][target_face].push_back({ i, false, edge.to, target_face, target_key });
  }

  for (auto node = std::size_t { 0 }; node < n; ++node) {
    auto const &box = boxes[node];
    for (auto face = 0; face < 4; ++face) {
      auto &list = requests[node][face];
      if (list.empty()) {
        continue;
      }
      std::stable_sort(list.begin(), list.end(), [](Endpoint const &a, Endpoint const &b) {
        if (a.key != b.key) {
          return a.key < b.key;
        }
        if (a.edge != b.edge) {
          return a.edge < b.edge;
        }
        return a.source > b.source;
      });
      auto const horizontal = is_horizontal_face(Face(face));
      auto const slots = horizontal ? std::max(1, box.width - 2) : std::max(1, box.height - 2);
      for (auto i = std::size_t { 0 }; i < list.size(); ++i) {
        auto slot = 0;
        if (list.size() <= std::size_t(slots)) {
          slot = int(i * std::size_t(slots) / list.size());
        } else {
          slot = int(i % std::size_t(slots));
        }
        auto coordinate = 0;
        if (horizontal) {
          coordinate = slots == 1 ? box.x + box.width / 2 : box.x + 1 + slot;
        } else {
          coordinate = slots == 1 ? box.y + box.height / 2 : box.y + 1 + slot;
        }
        auto point = Point { };
        switch (Face(face)) {
        case FACE_NORTH:
          point = { coordinate, box.y - 1 };
          break;
        case FACE_EAST:
          point = { box.right(), coordinate };
          break;
        case FACE_SOUTH:
          point = { coordinate, box.bottom() };
          break;
        case FACE_WEST:
          point = { box.x - 1, coordinate };
          break;
        }
        if (list[i].source) {
          starts[list[i].edge] = point;
        } else {
          ends[list[i].edge] = point;
        }
      }
    }
  }
}

}

std::vector<Color> default_graph_palette() {
  return {
    Color { uint8_t(0x28), uint8_t(0x69), uint8_t(0x83) },
    Color { uint8_t(0x3F), uint8_t(0x7F), uint8_t(0x5F) },
    Color { uint8_t(0x96), uint8_t(0x5D), uint8_t(0x0D) },
    Color { uint8_t(0x9C), uint8_t(0x4A), uint8_t(0x63) },
    Color { uint8_t(0x7A), uint8_t(0x5C), uint8_t(0x9E) },
    Color { uint8_t(0x3A), uint8_t(0x72), uint8_t(0x7B) },
    Color { uint8_t(0xB4), uint8_t(0x63), uint8_t(0x7A) },
    Color { uint8_t(0x56), uint8_t(0x94), uint8_t(0x9F) },
  };
}

GraphScene LayeredLayout::layout(Graph const &graph, LayoutOptions const &requested_options) const {
  auto options = requested_options;
  options.node_hpad = std::max(0, options.node_hpad);
  options.node_spacing = std::max(1, options.node_spacing);
  options.layer_spacing = std::max(1, options.layer_spacing);
  auto palette = options.palette.empty() ? default_graph_palette() : options.palette;
  if (palette.empty()) {
    palette.push_back(Color { 0, 0, 0 });
  }

  auto const n = graph.get_nodes().size();
  auto scene = GraphScene { };
  if (n == 0) {
    return scene;
  }

  auto sized = std::vector<SizedNode>(n);
  for (auto i = std::size_t { 0 }; i < n; ++i) {
    auto label = display_label(graph, i);
    auto const lines = split_label_lines(label);
    auto const label_width = graph_label_width(label, options.max_node_label_width);
    sized[i].label = std::move(label);
    sized[i].width = std::max(1, label_width) + 2 * options.node_hpad + 2;
    sized[i].height = std::max(1, int(lines.size())) + 2;
  }

  auto const ranks = initial_ranks(graph);
  auto const layers = order_layers(graph, ranks);
  auto const layer_count = layers.size();

  auto boxes = std::vector<Rectangle>(n);
  constexpr int margin = 2;
  if (options.flow == FlowDirection::DOWN) {
    auto max_layer_width = 0;
    auto layer_widths = std::vector<int>(layer_count, 0);
    for (auto rank = std::size_t { 0 }; rank < layer_count; ++rank) {
      auto width = 0;
      for (auto node : layers[rank]) {
        width += sized[node].width;
      }
      if (layers[rank].size() > 1) {
        width += int(layers[rank].size() - 1) * options.node_spacing;
      }
      layer_widths[rank] = width;
      max_layer_width = std::max(max_layer_width, width);
    }
    auto y = margin;
    for (auto rank = std::size_t { 0 }; rank < layer_count; ++rank) {
      auto layer_height = 0;
      for (auto node : layers[rank]) {
        layer_height = std::max(layer_height, sized[node].height);
      }
      auto x = margin + (max_layer_width - layer_widths[rank]) / 2;
      for (auto node : layers[rank]) {
        boxes[node] = Rectangle { x, y + (layer_height - sized[node].height) / 2, sized[node].width,
                                  sized[node].height };
        x += sized[node].width + options.node_spacing;
      }
      y += layer_height + options.layer_spacing;
    }
  } else {
    auto max_layer_height = 0;
    auto layer_heights = std::vector<int>(layer_count, 0);
    for (auto rank = std::size_t { 0 }; rank < layer_count; ++rank) {
      auto height = 0;
      for (auto node : layers[rank]) {
        height += sized[node].height;
      }
      if (layers[rank].size() > 1) {
        height += int(layers[rank].size() - 1) * options.node_spacing;
      }
      layer_heights[rank] = height;
      max_layer_height = std::max(max_layer_height, height);
    }
    auto x = margin;
    for (auto rank = std::size_t { 0 }; rank < layer_count; ++rank) {
      auto layer_width = 0;
      for (auto node : layers[rank]) {
        layer_width = std::max(layer_width, sized[node].width);
      }
      auto y = margin + (max_layer_height - layer_heights[rank]) / 2;
      for (auto node : layers[rank]) {
        boxes[node] = Rectangle { x + (layer_width - sized[node].width) / 2, y, sized[node].width,
                                  sized[node].height };
        y += sized[node].height + options.node_spacing;
      }
      x += layer_width + options.layer_spacing;
    }
  }

  auto max_right = 0;
  auto max_bottom = 0;
  for (auto const &box : boxes) {
    max_right = std::max(max_right, box.right());
    max_bottom = std::max(max_bottom, box.bottom());
  }
  auto const canvas_width = max_right + margin;
  auto const canvas_height = max_bottom + margin;
  auto router = EdgeRouter(canvas_width, canvas_height, boxes);

  auto const &edges = graph.get_edges();
  auto starts = std::vector<Point>(edges.size());
  auto ends = std::vector<Point>(edges.size());
  assign_ports(graph, options, ranks, boxes, starts, ends);

  auto routes = std::vector<std::vector<Point>>(edges.size());
  for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
    auto const &edge = edges[i];
    if (edge.from >= n or edge.to >= n) {
      continue;
    }
    if (edge.from == edge.to) {
      auto const &box = boxes[edge.from];
      auto const mid_y = box.y + box.height / 2;
      auto const mid_x = box.x + box.width / 2;
      auto start = Point { box.right(), mid_y };
      auto end = Point { mid_x, box.y - 1 };
      auto route = std::vector<Point> {
        start,
        Point { box.right() + 1, mid_y },
        Point { box.right() + 1, std::max(0, box.y - 2) },
        Point { mid_x, std::max(0, box.y - 2) },
        end,
      };
      if (box.y < 2) {
        route = { start, Point { box.right(), box.y - 1 }, end };
      }
      routes[i] = std::move(route);
      continue;
    }
    auto const [source_face, target_face] = faces_for(graph, options, edge.from, edge.to, ranks, boxes);
    auto const start_direction = face_direction(source_face);
    auto const end_direction = (face_direction(target_face) + 2) % 4;
    auto route = router.route(starts[i], ends[i], start_direction, end_direction);
    if (route.empty()) {
      route = { starts[i], Point { ends[i].x, starts[i].y }, ends[i] };
    }
    routes[i] = std::move(route);
  }

  auto node_color = [&](std::size_t index) -> Color {
    auto const &node = graph.get_nodes()[index];
    if (node.color) {
      return *node.color;
    }
    return palette[index % palette.size()];
  };

  for (auto i = std::size_t { 0 }; i < n; ++i) {
    auto const &node = graph.get_nodes()[i];
    auto const shape = node.shape.value_or(options.rounded_nodes ? NodeShape::ROUNDED : NodeShape::SQUARE);
    auto const color = node_color(i);
    auto scene_node = GraphSceneNode { };
    scene_node.bounds = boxes[i];
    scene_node.label = sized[i].label;
    scene_node.label_max_width = options.max_node_label_width;
    scene_node.rounded = shape == NodeShape::ROUNDED;
    scene_node.border_color = color;
    scene_node.foreground_color = color;
    scene.nodes.push_back(std::move(scene_node));
  }

  for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
    auto const &edge = edges[i];
    if (edge.from >= n or edge.to >= n) {
      continue;
    }
    auto scene_edge = GraphSceneEdge { };
    scene_edge.points = routes[i];
    scene_edge.arrow = graph.is_directed();
    scene_edge.rounded = options.rounded_edges;
    scene_edge.label = flatten_edge_label(edge.label);
    scene_edge.label_max_width = options.max_edge_label_width;
    if (options.edge_color == EdgeColorMode::SOURCE) {
      scene_edge.color = node_color(edge.from);
    } else if (options.edge_color == EdgeColorMode::TARGET) {
      scene_edge.color = node_color(edge.to);
    }
    if (not scene_edge.label.empty() and scene_edge.points.size() >= 2) {
      auto best = std::size_t { 0 };
      auto best_length = -1;
      for (auto p = std::size_t { 0 }; p + 1 < scene_edge.points.size(); ++p) {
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
      auto const mid = Point { (a.x + b.x) / 2, (a.y + b.y) / 2 };
      auto const width = graph_label_width(scene_edge.label, scene_edge.label_max_width);
      auto const pill_width = width + 2 * GRAPH_EDGE_LABEL_PADDING;
      auto const pill_left = std::max(0, mid.x - pill_width / 2);
      scene_edge.label_position = { pill_left + GRAPH_EDGE_LABEL_PADDING, mid.y };
    }
    scene.edges.push_back(std::move(scene_edge));
  }

  auto right = 0;
  auto bottom = 0;
  for (auto const &node : scene.nodes) {
    right = std::max(right, node.bounds.right());
    bottom = std::max(bottom, node.bounds.bottom());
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
  scene.size = Dimension { std::max(1, right + 1), std::max(1, bottom + 1) };
  return scene;
}

}
