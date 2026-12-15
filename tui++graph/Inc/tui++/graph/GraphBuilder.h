#pragma once

#include <tui++/Color.h>
#include <tui++/graph/Graph.h>

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>

namespace tui::graph {

// Builds a Graph from caller-chosen sparse source indices and keeps both
// directions of the source-to-graph mapping. Repeating a source index returns
// the mapping recorded the first time; a graph node reused by an existing id
// keeps its first source index in the inverse mapping. An edge with an
// unmapped endpoint is rejected with Graph::npos and records nothing.
//
// take_graph() moves the built graph out and leaves the builder empty with the
// same directedness; the mappings are spent with the moved graph.
class IndexedGraphBuilder {
public:
	explicit IndexedGraphBuilder(bool directed = true);

	std::size_t add_node(std::size_t source, std::string id,
						 std::string label = { });
	std::size_t add_edge(std::size_t source, std::size_t from_source,
						 std::size_t to_source, std::string label = { },
						 double weight = 1.0,
						 std::optional<Color> color = std::nullopt);

	Graph &get_graph() { return this->graph; }
	Graph const &get_graph() const { return this->graph; }
	Graph take_graph();

	std::optional<std::size_t> graph_node_index(std::size_t source) const;
	std::optional<std::size_t> graph_edge_index(std::size_t source) const;
	std::optional<std::size_t> source_node_index(std::size_t graph_node) const;
	std::optional<std::size_t> source_edge_index(std::size_t graph_edge) const;

private:
	Graph graph;
	std::unordered_map<std::size_t, std::size_t> node_by_source;
	std::unordered_map<std::size_t, std::size_t> node_source_by_graph;
	std::unordered_map<std::size_t, std::size_t> edge_by_source;
	std::unordered_map<std::size_t, std::size_t> edge_source_by_graph;
};

} // namespace tui::graph
