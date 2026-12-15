#include <tui++/graph/GraphBuilder.h>

#include <utility>

namespace tui::graph {

IndexedGraphBuilder::IndexedGraphBuilder(bool directed) :
	graph(directed) {}

std::size_t IndexedGraphBuilder::add_node(std::size_t source, std::string id,
										  std::string label) {
	if (auto existing = this->node_by_source.find(source);
		existing != this->node_by_source.end()) {
		return existing->second;
	}
	auto const graph_index =
		this->graph.add_node(std::move(id), std::move(label));
	this->node_by_source.emplace(source, graph_index);
	this->node_source_by_graph.try_emplace(graph_index, source);
	return graph_index;
}

std::size_t IndexedGraphBuilder::add_edge(
	std::size_t source, std::size_t from_source, std::size_t to_source,
	std::string label, double weight, std::optional<Color> color) {
	if (auto existing = this->edge_by_source.find(source);
		existing != this->edge_by_source.end()) {
		return existing->second;
	}
	auto const from = this->graph_node_index(from_source);
	auto const to = this->graph_node_index(to_source);
	if (not from or not to) {
		return Graph::npos;
	}
	auto const graph_index =
		this->graph.add_edge(*from, *to, std::move(label), weight, color);
	if (graph_index == Graph::npos) {
		return Graph::npos;
	}
	this->edge_by_source.emplace(source, graph_index);
	this->edge_source_by_graph.try_emplace(graph_index, source);
	return graph_index;
}

Graph IndexedGraphBuilder::take_graph() {
	auto result = std::move(this->graph);
	this->graph = Graph{result.is_directed()};
	this->node_by_source.clear();
	this->node_source_by_graph.clear();
	this->edge_by_source.clear();
	this->edge_source_by_graph.clear();
	return result;
}

std::optional<std::size_t>
IndexedGraphBuilder::graph_node_index(std::size_t source) const {
	if (auto it = this->node_by_source.find(source);
		it != this->node_by_source.end()) {
		return it->second;
	}
	return std::nullopt;
}

std::optional<std::size_t>
IndexedGraphBuilder::graph_edge_index(std::size_t source) const {
	if (auto it = this->edge_by_source.find(source);
		it != this->edge_by_source.end()) {
		return it->second;
	}
	return std::nullopt;
}

std::optional<std::size_t>
IndexedGraphBuilder::source_node_index(std::size_t graph_node) const {
	if (auto it = this->node_source_by_graph.find(graph_node);
		it != this->node_source_by_graph.end()) {
		return it->second;
	}
	return std::nullopt;
}

std::optional<std::size_t>
IndexedGraphBuilder::source_edge_index(std::size_t graph_edge) const {
	if (auto it = this->edge_source_by_graph.find(graph_edge);
		it != this->edge_source_by_graph.end()) {
		return it->second;
	}
	return std::nullopt;
}

} // namespace tui::graph
