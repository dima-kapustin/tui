#include <tui++/graph/LayeredLayout.h>

#include "LayeredLayoutDetail.h"

#include <tui++/graph/EdgeRouter.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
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

struct PlacementResult {
	GraphPlacement placement;
	std::vector<SizedNode> sized;
};

struct Item {
	bool cluster = false;
	std::size_t index = 0;

	friend bool operator==(Item const &, Item const &) = default;
};

// The cluster containment derived from the cluster node sets: a cluster whose
// nodes a strict subset of another's nests inside it, so one node can sit in
// nested subgraphs and each level gets its own column band.
struct ClusterTree {
	std::vector<std::vector<std::size_t>> members;
	std::vector<std::size_t> parent;
	std::vector<std::size_t> innermost;
	std::vector<std::vector<std::size_t>> children;
	std::vector<std::vector<std::size_t>> direct_nodes;
	std::vector<std::size_t> root_clusters;
	std::vector<std::size_t> root_nodes;
	std::size_t depth = 0;
};

ClusterTree build_cluster_tree(Graph const &graph, std::size_t node_count) {
	auto const &clusters = graph.get_clusters();
	auto const count = clusters.size();
	auto tree = ClusterTree{};
	tree.members.resize(count);
	tree.children.resize(count);
	tree.direct_nodes.resize(count);
	for (auto c = std::size_t{0}; c < count; ++c) {
		for (auto node : clusters[c].nodes) {
			if (node < node_count and
				std::find(tree.members[c].begin(), tree.members[c].end(), node) ==
					tree.members[c].end()) {
				tree.members[c].push_back(node);
			}
		}
	}
	auto contains = [&](std::size_t cluster, std::size_t node) {
		return std::find(tree.members[cluster].begin(),
						 tree.members[cluster].end(),
						 node) != tree.members[cluster].end();
	};
	tree.parent.assign(count, Graph::npos);
	for (auto c = std::size_t{0}; c < count; ++c) {
		// An empty cluster's set is a subset of every cluster; it stays a
		// root and produces no box.
		if (tree.members[c].empty()) {
			continue;
		}
		auto best = Graph::npos;
		for (auto d = std::size_t{0}; d < count; ++d) {
			if (d == c or tree.members[d].size() <= tree.members[c].size()) {
				continue;
			}
			auto subset = std::all_of(
				tree.members[c].begin(), tree.members[c].end(),
				[&](std::size_t node) { return contains(d, node); });
			if (not subset) {
				continue;
			}
			if (best == Graph::npos or
				tree.members[d].size() < tree.members[best].size()) {
				best = d;
			}
		}
		tree.parent[c] = best;
	}
	for (auto c = std::size_t{0}; c < count; ++c) {
		if (tree.parent[c] == Graph::npos) {
			tree.root_clusters.push_back(c);
		} else {
			tree.children[tree.parent[c]].push_back(c);
		}
	}
	tree.innermost.assign(node_count, Graph::npos);
	for (auto node = std::size_t{0}; node < node_count; ++node) {
		auto best = Graph::npos;
		for (auto c = std::size_t{0}; c < count; ++c) {
			if (not contains(c, node)) {
				continue;
			}
			if (best == Graph::npos or
				tree.members[c].size() < tree.members[best].size()) {
				best = c;
			}
		}
		tree.innermost[node] = best;
		if (best == Graph::npos) {
			tree.root_nodes.push_back(node);
		} else {
			tree.direct_nodes[best].push_back(node);
		}
	}
	for (auto node = std::size_t{0}; node < node_count; ++node) {
		auto chain = std::size_t{0};
		for (auto c = tree.innermost[node]; c != Graph::npos;
			 c = tree.parent[c]) {
			++chain;
		}
		tree.depth = std::max(tree.depth, chain);
	}
	return tree;
}

// The cluster-aware placement: every node and every cluster owns one column
// band across all layers, so cluster boundaries cannot overlap. Nested
// clusters recurse into their parent's band.
PlacementResult compute_clustered_placement(
	Graph const &graph, LayoutOptions const &options,
	std::vector<SizedNode> sized, std::vector<std::size_t> ranks,
	std::vector<std::vector<std::size_t>> const &layers) {
	auto const n = graph.get_nodes().size();
	auto const count = graph.get_clusters().size();
	auto const layer_count = layers.size();
	constexpr int margin = 2;
	// A cluster adds a border, a label row and an air cell on each side of its
	// content; the extra top row keeps edge ports clear of the label.
	constexpr int cluster_cross_pad = 2;
	constexpr int cluster_border = 4;
	constexpr int cluster_top_pad = 4;
	auto const down = options.flow == FlowDirection::DOWN;
	auto const cross_size = [&](std::size_t node) {
		return down ? sized[node].width : sized[node].height;
	};
	auto const main_size = [&](std::size_t node) {
		return down ? sized[node].height : sized[node].width;
	};

	auto const tree = build_cluster_tree(graph, n);
	auto container_items = [&](std::optional<std::size_t> container) {
		auto items = std::vector<Item>{};
		if (container) {
			for (auto cluster : tree.children[*container]) {
				items.push_back({true, cluster});
			}
			for (auto node : tree.direct_nodes[*container]) {
				items.push_back({false, node});
			}
		} else {
			for (auto cluster : tree.root_clusters) {
				items.push_back({true, cluster});
			}
			for (auto node : tree.root_nodes) {
				items.push_back({false, node});
			}
		}
		return items;
	};
	auto item_in = [&](std::optional<std::size_t> container,
					   std::size_t node) -> std::optional<Item> {
		auto inner = tree.innermost[node];
		if (not container) {
			if (inner == Graph::npos) {
				return Item{false, node};
			}
			auto cluster = inner;
			while (tree.parent[cluster] != Graph::npos) {
				cluster = tree.parent[cluster];
			}
			return Item{true, cluster};
		}
		if (inner == Graph::npos) {
			return std::nullopt;
		}
		auto cluster = inner;
		while (cluster != Graph::npos and cluster != *container and
			   tree.parent[cluster] != *container) {
			cluster = tree.parent[cluster];
		}
		if (cluster == *container) {
			return Item{false, node};
		}
		if (cluster == Graph::npos) {
			return std::nullopt;
		}
		return Item{true, cluster};
	};

	// Every item owns one fixed-width column across all ranks: a node its own
	// cross size, a cluster the sum of its items' columns plus the border and
	// air on both sides.
	std::function<int(Item)> item_width;
	item_width = [&](Item item) -> int {
		if (not item.cluster) {
			return cross_size(item.index);
		}
		auto total = 0;
		auto count = 0;
		for (auto const &child : container_items(item.index)) {
			total += item_width(child);
			++count;
		}
		if (count == 0) {
			return 0;
		}
		return total + (count - 1) * options.node_spacing + cluster_border;
	};

	struct Columns {
		std::vector<Item> items;
		std::vector<int> start;
		std::vector<int> width;
	};
	auto layout_columns = [&](std::optional<std::size_t> container) {
		auto columns = Columns{};
		for (auto rank = std::size_t{0}; rank < layer_count; ++rank) {
			for (auto node : layers[rank]) {
				if (auto item = item_in(container, node)) {
					if (std::find(columns.items.begin(), columns.items.end(),
								  *item) == columns.items.end()) {
						columns.items.push_back(*item);
					}
				}
			}
		}
		columns.start.resize(columns.items.size());
		columns.width.resize(columns.items.size());
		auto x = 0;
		for (auto i = std::size_t{0}; i < columns.items.size(); ++i) {
			columns.width[i] = item_width(columns.items[i]);
			columns.start[i] = x;
			x += columns.width[i];
			if (i + 1 < columns.items.size()) {
				x += options.node_spacing;
			}
		}
		return columns;
	};

	auto root_columns = layout_columns(std::nullopt);
	auto cluster_columns = std::vector<Columns>(count);
	for (auto c = std::size_t{0}; c < count; ++c) {
		cluster_columns[c] = layout_columns(c);
	}

	auto node_cross = std::vector<int>(n, 0);
	auto cluster_cross = std::vector<int>(count, 0);
	auto cluster_width = std::vector<int>(count, 0);
	std::function<void(Columns const &, int)> place_columns =
		[&](Columns const &columns, int content_x) {
			for (auto i = std::size_t{0}; i < columns.items.size(); ++i) {
				auto const &item = columns.items[i];
				auto const x = content_x + columns.start[i];
				if (not item.cluster) {
					node_cross[item.index] =
						x + (columns.width[i] - cross_size(item.index)) / 2;
				} else {
					cluster_cross[item.index] = x;
					cluster_width[item.index] = columns.width[i];
					place_columns(cluster_columns[item.index],
								  x + cluster_cross_pad);
				}
			}
		};
	place_columns(root_columns, margin);

	auto node_main = std::vector<int>(n, 0);
	auto cursor = margin + cluster_top_pad * int(tree.depth);
	for (auto rank = std::size_t{0}; rank < layer_count; ++rank) {
		auto layer_main = 0;
		for (auto node : layers[rank]) {
			layer_main = std::max(layer_main, main_size(node));
		}
		for (auto node : layers[rank]) {
			node_main[node] =
				cursor + (layer_main - main_size(node)) / 2;
		}
		// Every cluster owns rows above and below its member boxes; the gap
		// keeps neighbours in consecutive layers apart.
		cursor += layer_main + options.layer_spacing + 4;
	}

	auto cluster_top = std::vector<int>(count, 0);
	auto cluster_bottom = std::vector<int>(count, 0);
	auto cluster_valid = std::vector<bool>(count, false);
	std::function<void(std::size_t)> measure_cluster =
		[&](std::size_t c) {
			auto top = std::numeric_limits<int>::max();
			auto bottom = std::numeric_limits<int>::min();
			for (auto node : tree.direct_nodes[c]) {
				top = std::min(top, node_main[node]);
				bottom =
					std::max(bottom, node_main[node] + main_size(node));
			}
			for (auto child : tree.children[c]) {
				measure_cluster(child);
				if (not cluster_valid[child]) {
					continue;
				}
				top = std::min(top, cluster_top[child]);
				bottom = std::max(bottom, cluster_bottom[child]);
			}
			cluster_valid[c] = top != std::numeric_limits<int>::max();
			if (cluster_valid[c]) {
				cluster_top[c] = top - cluster_top_pad;
				cluster_bottom[c] = bottom + 2;
			}
		};
	for (auto c = std::size_t{0}; c < count; ++c) {
		if (tree.parent[c] == Graph::npos) {
			measure_cluster(c);
		}
	}

	auto placement = GraphPlacement{};
	placement.nodes.resize(n);
	for (auto i = std::size_t{0}; i < n; ++i) {
		placement.nodes[i] =
			down ? Rectangle{node_cross[i], node_main[i], sized[i].width,
							 sized[i].height}
				 : Rectangle{node_main[i], node_cross[i], sized[i].width,
							 sized[i].height};
	}
	for (auto c = std::size_t{0}; c < count; ++c) {
		if (not cluster_valid[c]) {
			continue;
		}
		auto bounds =
			down
				? Rectangle{cluster_cross[c], cluster_top[c],
							cluster_width[c],
							cluster_bottom[c] - cluster_top[c]}
				: Rectangle{cluster_top[c], cluster_cross[c],
							cluster_bottom[c] - cluster_top[c],
							cluster_width[c]};
		placement.clusters.push_back(GraphClusterPlacement{bounds, c});
	}
	auto max_right = 0;
	auto max_bottom = 0;
	for (auto const &box : placement.nodes) {
		max_right = std::max(max_right, box.right());
		max_bottom = std::max(max_bottom, box.bottom());
	}
	for (auto const &cluster : placement.clusters) {
		max_right = std::max(max_right, cluster.bounds.right());
		max_bottom = std::max(max_bottom, cluster.bounds.bottom());
	}
	placement.size = Dimension{max_right + margin, max_bottom + margin};
	placement.ranks = std::move(ranks);
	return {std::move(placement), std::move(sized)};
}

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
		// Shapes whose outline meets a face at its midpoint need odd box
		// dimensions so a centre cell exists and the port lands on the point.
		auto const shape = graph.get_nodes()[i].shape;
		if (shape and (sized[i].width % 2 == 0) and
			(*shape == GraphNodeShape::DIAMOND or *shape == GraphNodeShape::CIRCLE or
			 *shape == GraphNodeShape::CYLINDER)) {
			++sized[i].width;
		}
		if (shape and (sized[i].height % 2 == 0) and
			(*shape == GraphNodeShape::DIAMOND or *shape == GraphNodeShape::CIRCLE or
			 *shape == GraphNodeShape::STADIUM or *shape == GraphNodeShape::HEXAGON)) {
			++sized[i].height;
		}
	}

	auto ranks = detail::initial_ranks(graph);
	auto const layers = order_layers(graph, ranks);
	if (not graph.get_clusters().empty()) {
		return compute_clustered_placement(graph, options, std::move(sized),
										   std::move(ranks), layers);
	}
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
		Color{uint8_t(0x5C), uint8_t(0x78), uint8_t(0xE2)},
		Color{uint8_t(0x98), uint8_t(0x4E), uint8_t(0xA5)},
		Color{uint8_t(0xAD), uint8_t(0x6E), uint8_t(0x26)},
		Color{uint8_t(0xA3), uint8_t(0x49), uint8_t(0xAB)},
		Color{uint8_t(0x3A), uint8_t(0x82), uint8_t(0xB7)},
		Color{uint8_t(0x3F), uint8_t(0x7F), uint8_t(0x5F)},
		Color{uint8_t(0x9C), uint8_t(0x4A), uint8_t(0x63)},
		Color{uint8_t(0x3A), uint8_t(0x72), uint8_t(0x7B)},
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
	auto obstacles = boxes;
	for (auto const &placement_cluster : result.placement.clusters) {
		auto const &cluster = graph.get_clusters()[placement_cluster.cluster];
		auto const label = cluster.label.empty() ? cluster.id : cluster.label;
		if (not label.empty()) {
			obstacles.push_back(detail::cluster_label_bounds(
				placement_cluster.bounds, label));
		}
	}
	auto router = EdgeRouter(result.placement.size.width,
							 result.placement.size.height, obstacles);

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
	for (auto const &placement_cluster : result.placement.clusters) {
		auto const &cluster = graph.get_clusters()[placement_cluster.cluster];
		auto scene_cluster = GraphSceneCluster{};
		scene_cluster.bounds = placement_cluster.bounds;
		scene_cluster.label =
			cluster.label.empty() ? cluster.id : cluster.label;
		scene.clusters.push_back(std::move(scene_cluster));
	}

	auto const default_head =
		graph.is_directed() ? GraphEdgeHead::ARROW : GraphEdgeHead::NONE;
	for (auto i = std::size_t{0}; i < edges.size(); ++i) {
		auto const &edge = edges[i];
		if (edge.from >= n or edge.to >= n) {
			continue;
		}
		auto scene_edge = GraphSceneEdge{};
		scene_edge.points = routes[i];
		scene_edge.head = edge.head.value_or(default_head);
		scene_edge.tail = edge.tail.value_or(GraphEdgeHead::NONE);
		scene_edge.line = edge.line.value_or(GraphEdgeLine::SOLID);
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
	scene.size = Dimension{std::max(1, right + 1), std::max(1, bottom + 1)};
	return scene;
}

} // namespace tui::graph
