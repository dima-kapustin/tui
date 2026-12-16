#include <tui++/graph/LayeredLayout.h>

#include "LayeredLayoutDetail.h"

#include <tui++/graph/EdgeRouter.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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

struct PlacementResult {
	GraphPlacement placement;
	std::vector<SizedNode> sized;
};

std::vector<std::vector<std::size_t>>
order_layers(Graph const &graph, std::vector<std::size_t> const &ranks) {
	auto max_rank = std::size_t{0};
	for (auto rank : ranks) {
		max_rank = std::max(max_rank, rank);
	}
	auto layers = std::vector<std::vector<std::size_t>>(max_rank + 1);
	for (auto i = std::size_t{0}; i < ranks.size(); ++i) {
		layers[ranks[i]].push_back(i);
	}
	auto neighbors = std::vector<std::vector<std::size_t>>(ranks.size());
	for (auto const &edge : graph.get_edges()) {
		if (edge.from == edge.to or edge.from >= ranks.size() or
			edge.to >= ranks.size()) {
			continue;
		}
		neighbors[edge.from].push_back(edge.to);
		neighbors[edge.to].push_back(edge.from);
	}

	auto position = std::vector<int>(ranks.size(), 0);
	auto refresh_positions = [&] {
		for (auto const &layer : layers) {
			for (auto i = std::size_t{0}; i < layer.size(); ++i) {
				position[layer[i]] = int(i);
			}
		}
	};
	refresh_positions();

	auto reorder = [&](std::vector<std::size_t> &layer,
					   std::size_t neighbor_rank) {
		auto keys = std::vector<std::pair<double, std::size_t>>{};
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
			auto const barycenter =
				count > 0 ? sum / double(count) : double(position[node]);
			keys.push_back({barycenter, node});
		}
		std::stable_sort(keys.begin(), keys.end(),
						 [&](auto const &a, auto const &b) {
							 if (a.first != b.first) {
								 return a.first < b.first;
							 }
							 if (position[a.second] != position[b.second]) {
								 return position[a.second] < position[b.second];
							 }
							 return a.second < b.second;
						 });
		auto sorted = std::vector<std::size_t>{};
		sorted.reserve(layer.size());
		for (auto const &[barycenter, node] : keys) {
			(void)barycenter;
			sorted.push_back(node);
		}
		layer = std::move(sorted);
		for (auto i = std::size_t{0}; i < layer.size(); ++i) {
			position[layer[i]] = int(i);
		}
	};

	for (auto iteration = 0; iteration < 4; ++iteration) {
		for (auto rank = std::size_t{1}; rank < layers.size(); ++rank) {
			reorder(layers[rank], rank - 1);
		}
		for (auto rank = layers.size(); rank-- > 1;) {
			reorder(layers[rank - 1], rank);
		}
	}
	return layers;
}

PlacementResult compute_placement(Graph const &graph,
								  LayoutOptions const &options) {
	auto const n = graph.get_nodes().size();
	if (n == 0) {
		return {};
	}

	auto sized = std::vector<SizedNode>(n);
	for (auto i = std::size_t{0}; i < n; ++i) {
		auto label = detail::display_label(graph, i);
		auto const lines = split_label_lines(label);
		auto const label_width =
			graph_label_width(label, options.max_node_label_width);
		sized[i].label = std::move(label);
		sized[i].width = std::max(1, label_width) + 2 * options.node_hpad + 2;
		sized[i].height = std::max(1, int(lines.size())) + 2;
	}

	auto ranks = detail::initial_ranks(graph);
	auto const layers = order_layers(graph, ranks);
	auto const layer_count = layers.size();

	auto boxes = std::vector<Rectangle>(n);
	constexpr int margin = 2;
	if (options.flow == FlowDirection::DOWN) {
		auto max_layer_width = 0;
		auto layer_widths = std::vector<int>(layer_count, 0);
		for (auto rank = std::size_t{0}; rank < layer_count; ++rank) {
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
		for (auto rank = std::size_t{0}; rank < layer_count; ++rank) {
			auto layer_height = 0;
			for (auto node : layers[rank]) {
				layer_height = std::max(layer_height, sized[node].height);
			}
			auto x = margin + (max_layer_width - layer_widths[rank]) / 2;
			for (auto node : layers[rank]) {
				boxes[node] =
					Rectangle{x, y + (layer_height - sized[node].height) / 2,
							  sized[node].width, sized[node].height};
				x += sized[node].width + options.node_spacing;
			}
			y += layer_height + options.layer_spacing;
		}
	} else {
		auto max_layer_height = 0;
		auto layer_heights = std::vector<int>(layer_count, 0);
		for (auto rank = std::size_t{0}; rank < layer_count; ++rank) {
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
		for (auto rank = std::size_t{0}; rank < layer_count; ++rank) {
			auto layer_width = 0;
			for (auto node : layers[rank]) {
				layer_width = std::max(layer_width, sized[node].width);
			}
			auto y = margin + (max_layer_height - layer_heights[rank]) / 2;
			for (auto node : layers[rank]) {
				boxes[node] =
					Rectangle{x + (layer_width - sized[node].width) / 2, y,
							  sized[node].width, sized[node].height};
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
	auto placement = GraphPlacement{};
	placement.nodes = std::move(boxes);
	placement.size = Dimension{max_right + margin, max_bottom + margin};
	placement.ranks = std::move(ranks);
	return {std::move(placement), std::move(sized)};
}

} // namespace

std::vector<Color> default_graph_palette() {
	return {
		Color{uint8_t(0x28), uint8_t(0x69), uint8_t(0x83)},
		Color{uint8_t(0x3F), uint8_t(0x7F), uint8_t(0x5F)},
		Color{uint8_t(0x96), uint8_t(0x5D), uint8_t(0x0D)},
		Color{uint8_t(0x9C), uint8_t(0x4A), uint8_t(0x63)},
		Color{uint8_t(0x7A), uint8_t(0x5C), uint8_t(0x9E)},
		Color{uint8_t(0x3A), uint8_t(0x72), uint8_t(0x7B)},
		Color{uint8_t(0xB4), uint8_t(0x63), uint8_t(0x7A)},
		Color{uint8_t(0x56), uint8_t(0x94), uint8_t(0x9F)},
	};
}

GraphPlacement
LayeredLayout::place(Graph const &graph,
					 LayoutOptions const &requested_options) const {
	auto const options = detail::normalized_options(requested_options);
	return compute_placement(graph, options).placement;
}

GraphScene LayeredLayout::layout(Graph const &graph,
								 LayoutOptions const &requested_options) const {
	auto const options = detail::normalized_options(requested_options);
	auto result = compute_placement(graph, options);
	auto const n = result.placement.nodes.size();
	auto scene = GraphScene{};
	scene.directed = graph.is_directed();
	if (n == 0) {
		return scene;
	}

	auto const &boxes = result.placement.nodes;
	auto const &ranks = result.placement.ranks;
	auto const &sized = result.sized;
	auto router = EdgeRouter(result.placement.size.width,
							 result.placement.size.height, boxes);

	auto const &edges = graph.get_edges();
	auto starts = std::vector<Point>(edges.size());
	auto ends = std::vector<Point>(edges.size());
	detail::assign_ports(graph, options, ranks, boxes, starts, ends);

	auto routes = std::vector<std::vector<Point>>(edges.size());
	for (auto i = std::size_t{0}; i < edges.size(); ++i) {
		auto const &edge = edges[i];
		if (edge.from >= n or edge.to >= n) {
			continue;
		}
		if (edge.from == edge.to) {
			routes[i] = detail::self_loop_route(boxes[edge.from]);
			continue;
		}
		auto const [source_face, target_face] =
			detail::faces_for(graph, options, edge.from, edge.to, ranks, boxes);
		auto const start_direction = detail::face_direction(source_face);
		auto const end_direction =
			(detail::face_direction(target_face) + 2) % 4;
		auto route =
			router.route(starts[i], ends[i], start_direction, end_direction);
		if (route.empty()) {
			route = {starts[i], Point{ends[i].x, starts[i].y}, ends[i]};
		}
		routes[i] = std::move(route);
	}

	for (auto i = std::size_t{0}; i < n; ++i) {
		scene.nodes.push_back(detail::make_scene_node(
			graph, options, i, boxes[i], sized[i].label));
	}

	for (auto i = std::size_t{0}; i < edges.size(); ++i) {
		auto const &edge = edges[i];
		if (edge.from >= n or edge.to >= n) {
			continue;
		}
		auto scene_edge = GraphSceneEdge{};
		scene_edge.points = routes[i];
		scene_edge.arrow = graph.is_directed();
		scene_edge.rounded = options.rounded_edges;
		scene_edge.label = detail::flatten_edge_label(edge.label);
		scene_edge.label_max_width = options.max_edge_label_width;
		scene_edge.source_node = edge.from;
		scene_edge.target_node = edge.to;
		scene_edge.color = detail::scene_edge_color(graph, options, edge);
		if (not scene_edge.label.empty() and scene_edge.points.size() >= 2) {
			auto best = std::size_t{0};
			auto best_length = -1;
			for (auto p = std::size_t{0}; p + 1 < scene_edge.points.size();
				 ++p) {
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
			auto const mid = Point{(a.x + b.x) / 2, (a.y + b.y) / 2};
			auto const width =
				graph_label_width(scene_edge.label, scene_edge.label_max_width);
			auto const pill_width = width + 2 * GRAPH_EDGE_LABEL_PADDING;
			auto const pill_left = std::max(0, mid.x - pill_width / 2);
			scene_edge.label_position = {pill_left + GRAPH_EDGE_LABEL_PADDING,
										 mid.y};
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
	scene.size = Dimension{std::max(1, right + 1), std::max(1, bottom + 1)};
	return scene;
}

} // namespace tui::graph
