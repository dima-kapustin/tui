#pragma once

#include <tui++/Color.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui::graph {

enum class NodeShape {
  SQUARE,
  ROUNDED,
};

struct Node {
  std::string id;
  std::string label;
  std::optional<Color> color;
  std::optional<NodeShape> shape;
};

struct Edge {
  std::size_t from = 0;
  std::size_t to = 0;
  std::string label;
  double weight = 1.0;
  std::optional<Color> color;
};

// A directed or undirected graph: nodes keep their id, label and optional
// color/shape; edges refer to node indices and carry an optional label,
// weight and color.
class Graph {
  bool directed = true;
  std::vector<Node> nodes;
  std::vector<Edge> edges;

public:
  static constexpr std::size_t npos = static_cast<std::size_t>(-1);

  Graph(bool directed = true);

  bool is_directed() const {
    return this->directed;
  }

  // Adds `id`, or returns the existing node's index. A non-empty label
  // replaces the node's label.
  std::size_t add_node(std::string id, std::string label = { });

  std::size_t find_node(std::string_view id) const;

  std::size_t add_edge(std::size_t from, std::size_t to, std::string label = { },
                       double weight = 1.0, std::optional<Color> color = std::nullopt);

  std::vector<Node>& get_nodes() {
    return this->nodes;
  }

  std::vector<Node> const& get_nodes() const {
    return this->nodes;
  }

  std::vector<Edge>& get_edges() {
    return this->edges;
  }

  std::vector<Edge> const& get_edges() const {
    return this->edges;
  }
};

}
