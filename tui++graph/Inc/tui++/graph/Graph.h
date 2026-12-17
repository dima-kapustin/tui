#pragma once

#include <tui++/Color.h>
#include <tui++/graph/GraphScene.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui::graph {

// The model names the scene's outline enum directly, so a shape reaches the
// viewer's delegates without conversion.
using NodeShape = GraphNodeShape;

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
  // Unset markers take the layout defaults: a directed graph puts an arrow at
  // the target, an undirected one keeps both ends plain; the line is solid.
  std::optional<GraphEdgeHead> head;
  std::optional<GraphEdgeHead> tail;
  std::optional<GraphEdgeLine> line;
};

// A named group of nodes the layout encloses in one boundary (a subgraph). A
// cluster whose nodes are a subset of another's nests inside it.
struct Cluster {
  std::string id;
  std::string label;
  std::vector<std::size_t> nodes;
};

// A directed or undirected graph: nodes keep their id, label and optional
// color/shape; edges refer to node indices and carry an optional label,
// weight, color, end markers and line style; clusters group nodes under a
// label.
class Graph {
  bool directed = true;
  std::vector<Node> nodes;
  std::vector<Edge> edges;
  std::vector<Cluster> clusters;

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

  // Adds a cluster, or returns the existing cluster's index; a non-empty label
  // replaces the label.
  std::size_t add_cluster(std::string id, std::string label = { });

  std::size_t find_cluster(std::string_view id) const;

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

  std::vector<Cluster>& get_clusters() {
    return this->clusters;
  }

  std::vector<Cluster> const& get_clusters() const {
    return this->clusters;
  }
};

}
