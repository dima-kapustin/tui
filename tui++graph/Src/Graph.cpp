#include <tui++/graph/Graph.h>

#include <utility>

namespace tui::graph {

Graph::Graph(bool directed) :
    directed(directed) {
}

std::size_t Graph::find_node(std::string_view id) const {
  for (auto i = std::size_t { 0 }; i < this->nodes.size(); ++i) {
    if (this->nodes[i].id == id) {
      return i;
    }
  }
  return npos;
}

std::size_t Graph::add_node(std::string id, std::string label) {
  if (auto existing = find_node(id); existing != npos) {
    if (not label.empty()) {
      this->nodes[existing].label = std::move(label);
    }
    return existing;
  }
  auto node = Node { std::move(id), std::move(label), std::nullopt, std::nullopt };
  this->nodes.push_back(std::move(node));
  return this->nodes.size() - 1;
}

std::size_t Graph::add_edge(std::size_t from, std::size_t to, std::string label, double weight,
                            std::optional<Color> color) {
  if (from >= this->nodes.size() or to >= this->nodes.size()) {
    return npos;
  }
  auto edge = Edge { from, to, std::move(label), weight, color, std::nullopt, std::nullopt, std::nullopt };
  this->edges.push_back(std::move(edge));
  return this->edges.size() - 1;
}

std::size_t Graph::add_cluster(std::string id, std::string label) {
  if (auto existing = find_cluster(id); existing != npos) {
    if (not label.empty()) {
      this->clusters[existing].label = std::move(label);
    }
    return existing;
  }
  this->clusters.push_back(Cluster { std::move(id), std::move(label), { } });
  return this->clusters.size() - 1;
}

std::size_t Graph::find_cluster(std::string_view id) const {
  for (auto i = std::size_t { 0 }; i < this->clusters.size(); ++i) {
    if (this->clusters[i].id == id) {
      return i;
    }
  }
  return npos;
}

}
