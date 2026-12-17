#include "LayeredLayoutDetail.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <queue>
#include <string>
#include <utility>

namespace tui::graph::detail {

namespace {

int center_x(Rectangle const &box) { return box.x + box.width / 2; }

int center_y(Rectangle const &box) { return box.y + box.height / 2; }

bool is_horizontal_face(Face face) {
	return face == FACE_NORTH or face == FACE_SOUTH;
}

struct Endpoint {
	std::size_t edge = 0;
	bool source = true;
	std::size_t node = 0;
	Face face = FACE_SOUTH;
	int key = 0;
};

struct SideSpan {
	int first = 0;
	int last = 0;
};

SideSpan side_span(Rectangle const &box, Face face) {
	auto const horizontal = face == FACE_NORTH or face == FACE_SOUTH;
	auto const size = horizontal ? box.width : box.height;
	auto const start = horizontal ? box.x : box.y;
	auto const mid = start + size / 2;
	if (size < 3) {
		return {mid, mid};
	}
	return {start + 1, start + size - 2};
}

Color node_color(Graph const &graph, LayoutOptions const &options,
				 std::size_t index) {
	auto const &node = graph.get_nodes()[index];
	if (node.color) {
		return *node.color;
	}
	auto const &palette = options.palette;
	return palette[index % palette.size()];
}

} // namespace

LayoutOptions normalized_options(LayoutOptions options) {
	options.node_hpad = std::max(0, options.node_hpad);
	options.node_spacing = std::max(1, options.node_spacing);
	options.layer_spacing = std::max(1, options.layer_spacing);
	if (options.palette.empty()) {
		options.palette = default_graph_palette();
	}
	if (options.palette.empty()) {
		options.palette.push_back(Color{0, 0, 0});
	}
	return options;
}

std::string display_label(Graph const &graph, std::size_t index) {
	auto const &node = graph.get_nodes()[index];
	return node.label.empty() ? node.id : node.label;
}

std::string flatten_edge_label(std::string_view label) {
	auto result = std::string(label);
	std::replace(result.begin(), result.end(), '\n', ' ');
	return result;
}

std::vector<std::size_t> initial_ranks(Graph const &graph) {
	auto const n = graph.get_nodes().size();
	auto ranks = std::vector<std::size_t>(n, 0);
	if (n == 0) {
		return ranks;
	}
	auto const &edges = graph.get_edges();
	if (graph.is_directed()) {
		auto adjacency =
			std::vector<std::vector<std::pair<std::size_t, std::size_t>>>(n);
		for (auto i = std::size_t{0}; i < edges.size(); ++i) {
			auto const &edge = edges[i];
			if (edge.from != edge.to and edge.from < n and edge.to < n) {
				adjacency[edge.from].push_back({edge.to, i});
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
		for (auto i = std::size_t{0}; i < n; ++i) {
			if (state[i] == 0) {
				dfs(dfs, i);
			}
		}

		auto layering_edges = std::vector<std::vector<std::size_t>>(n);
		auto indegree = std::vector<int>(n, 0);
		for (auto i = std::size_t{0}; i < edges.size(); ++i) {
			auto const &edge = edges[i];
			if (edge.from == edge.to or edge.from >= n or edge.to >= n) {
				continue;
			}
			auto from = reversed[i] ? edge.to : edge.from;
			auto to = reversed[i] ? edge.from : edge.to;
			layering_edges[from].push_back(to);
			++indegree[to];
		}
		auto ready = std::queue<std::size_t>{};
		for (auto i = std::size_t{0}; i < n; ++i) {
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
	for (auto root = std::size_t{0}; root < n; ++root) {
		if (visited[root]) {
			continue;
		}
		visited[root] = true;
		ranks[root] = 0;
		auto queue = std::queue<std::size_t>{};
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

std::pair<Face, Face> faces_for(Graph const &, LayoutOptions const &options,
								std::size_t from, std::size_t to,
								std::vector<std::size_t> const &ranks,
								std::vector<Rectangle> const &boxes) {
	auto const rank_from = ranks[from];
	auto const rank_to = ranks[to];
	if (options.flow == FlowDirection::DOWN) {
		if (rank_to > rank_from) {
			return {FACE_SOUTH, FACE_NORTH};
		}
		if (rank_to < rank_from) {
			return {FACE_NORTH, FACE_SOUTH};
		}
		if (center_x(boxes[to]) >= center_x(boxes[from])) {
			return {FACE_EAST, FACE_WEST};
		}
		return {FACE_WEST, FACE_EAST};
	}
	if (rank_to > rank_from) {
		return {FACE_EAST, FACE_WEST};
	}
	if (rank_to < rank_from) {
		return {FACE_WEST, FACE_EAST};
	}
	if (center_y(boxes[to]) >= center_y(boxes[from])) {
		return {FACE_SOUTH, FACE_NORTH};
	}
	return {FACE_NORTH, FACE_SOUTH};
}

void assign_ports(Graph const &graph, LayoutOptions const &options,
				  std::vector<std::size_t> const &ranks,
				  std::vector<Rectangle> const &boxes,
				  std::vector<Point> &starts, std::vector<Point> &ends) {
	auto const n = graph.get_nodes().size();
	auto requests = std::vector<std::array<std::vector<Endpoint>, 4>>(n);
	auto const &edges = graph.get_edges();
	for (auto i = std::size_t{0}; i < edges.size(); ++i) {
		auto const &edge = edges[i];
		if (edge.from == edge.to or edge.from >= n or edge.to >= n) {
			continue;
		}
		auto const [source_face, target_face] =
			faces_for(graph, options, edge.from, edge.to, ranks, boxes);
		auto const source_key = is_horizontal_face(source_face)
									? center_x(boxes[edge.to])
									: center_y(boxes[edge.to]);
		auto const target_key = is_horizontal_face(target_face)
									? center_x(boxes[edge.from])
									: center_y(boxes[edge.from]);
		requests[edge.from][source_face].push_back(
			{i, true, edge.from, source_face, source_key});
		requests[edge.to][target_face].push_back(
			{i, false, edge.to, target_face, target_key});
	}

	for (auto node = std::size_t{0}; node < n; ++node) {
		auto const &box = boxes[node];
		for (auto face = 0; face < 4; ++face) {
			auto &list = requests[node][face];
			if (list.empty()) {
				continue;
			}
			std::stable_sort(list.begin(), list.end(),
							 [](Endpoint const &a, Endpoint const &b) {
								 if (a.key != b.key) {
									 return a.key < b.key;
								 }
								 if (a.edge != b.edge) {
									 return a.edge < b.edge;
								 }
								 return a.source > b.source;
							 });
			auto const span = side_span(box, Face(face));
			auto const horizontal = is_horizontal_face(Face(face));
			auto const size = horizontal ? box.width : box.height;
			auto const origin = horizontal ? box.x : box.y;
			for (auto i = std::size_t{0}; i < list.size(); ++i) {
				auto const offset = size * int(i + 1) / int(list.size() + 1);
				auto const coordinate =
					std::clamp(origin + offset, span.first, span.last);
				auto point = Point{};
				switch (Face(face)) {
				case FACE_NORTH:
					point = {coordinate, box.y - 1};
					break;
				case FACE_EAST:
					point = {box.right(), coordinate};
					break;
				case FACE_SOUTH:
					point = {coordinate, box.bottom()};
					break;
				case FACE_WEST:
					point = {box.x - 1, coordinate};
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

Rectangle cluster_label_bounds(Rectangle const &bounds, std::string_view label) {
	auto const width = graph_label_width(label, std::max(0, bounds.width - 4));
	return Rectangle{bounds.x + 1, bounds.y + 1,
					 std::min(std::max(1, bounds.width - 2), width + 3), 1};
}

std::vector<Point> self_loop_route(Rectangle const &box) {
	auto const mid_y = box.y + box.height / 2;
	auto const mid_x = box.x + box.width / 2;
	auto start = Point{box.right(), mid_y};
	auto end = Point{mid_x, box.y - 1};
	if (box.y < 2) {
		return {start, Point{box.right(), box.y - 1}, end};
	}
	return {start, Point{box.right() + 1, mid_y},
			Point{box.right() + 1, std::max(0, box.y - 2)},
			Point{mid_x, std::max(0, box.y - 2)}, end};
}

GraphSceneNode make_scene_node(Graph const &graph, LayoutOptions const &options,
							   std::size_t index, Rectangle const &bounds,
							   std::string const &label) {
	auto const &node = graph.get_nodes()[index];
	auto const shape = node.shape.value_or(
		options.rounded_nodes ? NodeShape::ROUNDED : NodeShape::SQUARE);
	auto const color = node_color(graph, options, index);
	auto scene_node = GraphSceneNode{};
	scene_node.bounds = bounds;
	scene_node.label = label;
	scene_node.label_max_width = options.max_node_label_width;
	scene_node.shape = shape;
	scene_node.border_color = color;
	scene_node.foreground_color = color;
	return scene_node;
}

std::optional<Color> scene_edge_color(Graph const &graph,
									  LayoutOptions const &options,
									  Edge const &edge) {
	if (edge.color) {
		return edge.color;
	}
	if (options.edge_color == EdgeColorMode::SOURCE) {
		return node_color(graph, options, edge.from);
	}
	if (options.edge_color == EdgeColorMode::TARGET) {
		return node_color(graph, options, edge.to);
	}
	return std::nullopt;
}

} // namespace tui::graph::detail
