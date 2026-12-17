#include <tui++/graph/WindowedLayout.h>

#include "LayeredLayoutDetail.h"

#include <tui++/graph/EdgeRouter.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

namespace tui::graph {

namespace {

constexpr int WINDOW_ROUTE_PADDING = 1;

Point offset_point(Point point, Rectangle const &origin) {
	return {point.x - origin.x, point.y - origin.y};
}

std::vector<Point> simplify_route(std::vector<Point> const &points) {
	auto result = std::vector<Point>{};
	for (auto const &point : points) {
		if (not result.empty() and result.back() == point) {
			continue;
		}
		if (result.size() >= 2) {
			auto const &previous = result[result.size() - 2];
			auto const &last = result.back();
			if ((previous.x == last.x and last.x == point.x) or
				(previous.y == last.y and last.y == point.y)) {
				result.back() = point;
				continue;
			}
		}
		result.push_back(point);
	}
	return result;
}

bool clip_segment(Point const &a, Point const &b, Rectangle const &viewport,
				  Point &out_a, Point &out_b) {
	if (a.x == b.x) {
		if (a.x < viewport.x or a.x >= viewport.right()) {
			return false;
		}
		auto const low = std::max(std::min(a.y, b.y), viewport.y);
		auto const high = std::min(std::max(a.y, b.y), viewport.bottom() - 1);
		if (low > high) {
			return false;
		}
		if (a.y <= b.y) {
			out_a = {a.x, low};
			out_b = {a.x, high};
		} else {
			out_a = {a.x, high};
			out_b = {a.x, low};
		}
		return true;
	}
	if (a.y == b.y) {
		if (a.y < viewport.y or a.y >= viewport.bottom()) {
			return false;
		}
		auto const low = std::max(std::min(a.x, b.x), viewport.x);
		auto const high = std::min(std::max(a.x, b.x), viewport.right() - 1);
		if (low > high) {
			return false;
		}
		if (a.x <= b.x) {
			out_a = {low, a.y};
			out_b = {high, a.y};
		} else {
			out_a = {high, a.y};
			out_b = {low, a.y};
		}
		return true;
	}
	return false;
}

std::vector<std::vector<Point>> clip_runs(std::vector<Point> const &points,
										  Rectangle const &viewport) {
	auto runs = std::vector<std::vector<Point>>{};
	auto current = std::vector<Point>{};
	auto flush = [&] {
		if (current.size() >= 2) {
			runs.push_back(std::move(current));
		}
		current.clear();
	};
	for (auto i = std::size_t{1}; i < points.size(); ++i) {
		auto const &a = points[i - 1];
		auto const &b = points[i];
		if (a == b) {
			continue;
		}
		auto clipped_a = Point{};
		auto clipped_b = Point{};
		if (not clip_segment(a, b, viewport, clipped_a, clipped_b)) {
			flush();
			continue;
		}
		if (not current.empty() and current.back() == clipped_a) {
			if (current.back() != clipped_b) {
				current.push_back(clipped_b);
			}
		} else {
			flush();
			current.push_back(clipped_a);
			if (clipped_b != clipped_a) {
				current.push_back(clipped_b);
			}
		}
	}
	flush();
	return runs;
}

long route_length(std::vector<Point> const &points) {
	auto length = long{0};
	for (auto i = std::size_t{1}; i < points.size(); ++i) {
		length += std::abs(points[i].x - points[i - 1].x) +
				  std::abs(points[i].y - points[i - 1].y);
	}
	return length;
}

std::size_t longest_run(std::vector<std::vector<Point>> const &runs) {
	auto selected = std::size_t{0};
	auto best = long{-1};
	for (auto i = std::size_t{0}; i < runs.size(); ++i) {
		auto const length = route_length(runs[i]);
		if (length > best) {
			best = length;
			selected = i;
		}
	}
	return selected;
}

struct ClippedRoute {
	std::vector<Point> points;
	bool reaches_target = false;
};

ClippedRoute clip_to_viewport(std::vector<Point> const &points,
							  Rectangle const &viewport, Point const &target) {
	auto const runs = clip_runs(points, viewport);
	if (runs.empty()) {
		return {};
	}
	auto selected = std::size_t{0};
	auto const target_inside = viewport.contains(target.x, target.y);
	if (target_inside) {
		auto found = false;
		for (auto i = std::size_t{0}; i < runs.size(); ++i) {
			if (runs[i].back() == target) {
				selected = i;
				found = true;
				break;
			}
		}
		if (not found) {
			selected = longest_run(runs);
		}
	} else {
		selected = longest_run(runs);
	}
	auto result = ClippedRoute{};
	auto const &run = runs[selected];
	result.reaches_target = target_inside and run.back() == target;
	auto const simplified = simplify_route(run);
	if (simplified.size() < 2) {
		return {};
	}
	for (auto const &point : simplified) {
		result.points.push_back(offset_point(point, viewport));
	}
	return result;
}

Point step_in_direction(int direction) {
	switch (direction) {
	case 0:
		return {0, -1};
	case 1:
		return {1, 0};
	case 2:
		return {0, 1};
	case 3:
		return {-1, 0};
	}
	return {0, 0};
}

std::vector<Point> elbow_route(Point start, Point target,
							   detail::Face source_face,
							   detail::Face target_face, FlowDirection flow) {
	auto const start_direction = detail::face_direction(source_face);
	auto const end_direction = (detail::face_direction(target_face) + 2) % 4;
	auto const source_step = step_in_direction(start_direction);
	auto const target_step = step_in_direction(end_direction);
	auto const source_out =
		Point{start.x + source_step.x, start.y + source_step.y};
	auto const target_in =
		Point{target.x - target_step.x, target.y - target_step.y};
	auto points = std::vector<Point>{start, source_out};
	if (flow == FlowDirection::DOWN) {
		auto const mid_y = (source_out.y + target_in.y) / 2;
		points.push_back({source_out.x, mid_y});
		points.push_back({target_in.x, mid_y});
	} else {
		auto const mid_x = (source_out.x + target_in.x) / 2;
		points.push_back({mid_x, source_out.y});
		points.push_back({mid_x, target_in.y});
	}
	points.push_back(target_in);
	points.push_back(target);
	return simplify_route(points);
}

void place_edge_label(GraphSceneEdge &scene_edge, Dimension const &size) {
	if (scene_edge.label.empty() or scene_edge.points.size() < 2) {
		return;
	}
	auto best = std::size_t{0};
	auto best_length = -1;
	for (auto i = std::size_t{0}; i + 1 < scene_edge.points.size(); ++i) {
		auto const &a = scene_edge.points[i];
		auto const &b = scene_edge.points[i + 1];
		auto const length = std::abs(b.x - a.x) + std::abs(b.y - a.y);
		if (length > best_length) {
			best_length = length;
			best = i;
		}
	}
	auto const &a = scene_edge.points[best];
	auto const &b = scene_edge.points[best + 1];
	auto const mid = Point{(a.x + b.x) / 2, (a.y + b.y) / 2};
	auto const width =
		graph_label_width(scene_edge.label, scene_edge.label_max_width);
	auto const pill_width = width + 2 * GRAPH_EDGE_LABEL_PADDING;
	auto const pill_left = std::max(0, mid.x - pill_width / 2);
	auto const label_position =
		Point{pill_left + GRAPH_EDGE_LABEL_PADDING, mid.y};
	auto const viewport = Rectangle{0, 0, size.width, size.height};
	if (viewport.contains(pill_left, mid.y, pill_width, 1)) {
		scene_edge.label_position = label_position;
	} else {
		scene_edge.label.clear();
		scene_edge.label_position = {};
	}
}

} // namespace

WindowedScene WindowedLayout::layout(Graph const &graph,
									 GraphPlacement const &placement,
									 LayoutOptions const &requested_options,
									 Rectangle viewport) const {
	auto result = WindowedScene{};
	result.scene.size =
		Dimension{std::max(0, viewport.width), std::max(0, viewport.height)};
	result.scene.directed = graph.is_directed();
	auto const node_count = graph.get_nodes().size();
	if (viewport.width <= 0 or viewport.height <= 0 or
		placement.nodes.size() != node_count) {
		return result;
	}

	auto const options = detail::normalized_options(requested_options);
	auto node_scene_indices = std::vector<std::optional<std::size_t>>(node_count);

	for (auto i = std::size_t{0}; i < node_count; ++i) {
		auto const &box = placement.nodes[i];
		if (not box.intersects(viewport)) {
			continue;
		}
		auto bounds = offset_point(Point{box.x, box.y}, viewport);
		result.scene.nodes.push_back(detail::make_scene_node(
			graph, options, i,
			Rectangle{bounds.x, bounds.y, box.width, box.height},
			detail::display_label(graph, i)));
		result.node_indices.push_back(i);
		node_scene_indices[i] = result.scene.nodes.size() - 1;
	}

	auto const ranks = placement.ranks.size() == node_count
						   ? placement.ranks
						   : detail::initial_ranks(graph);
	auto const &edges = graph.get_edges();
	auto starts = std::vector<Point>(edges.size());
	auto ends = std::vector<Point>(edges.size());
	detail::assign_ports(graph, options, ranks, placement.nodes, starts, ends);

	auto const padded = Rectangle{viewport.x - WINDOW_ROUTE_PADDING,
								  viewport.y - WINDOW_ROUTE_PADDING,
								  viewport.width + 2 * WINDOW_ROUTE_PADDING,
								  viewport.height + 2 * WINDOW_ROUTE_PADDING};
	auto obstacles = std::vector<Rectangle>{};
	auto const add_obstacle = [&](Rectangle const &box) {
		if (not box.intersects(padded)) {
			return;
		}
		auto clipped = box & padded;
		if (clipped.width > 0 and clipped.height > 0) {
			auto const origin =
				offset_point(Point{clipped.x, clipped.y}, padded);
			obstacles.push_back(
				Rectangle{origin.x, origin.y, clipped.width, clipped.height});
		}
	};
	for (auto const &box : placement.nodes) {
		add_obstacle(box);
	}
	for (auto const &placement_cluster : placement.clusters) {
		if (placement_cluster.cluster >= graph.get_clusters().size()) {
			continue;
		}
		auto const &cluster = graph.get_clusters()[placement_cluster.cluster];
		auto const label = cluster.label.empty() ? cluster.id : cluster.label;
		if (not label.empty()) {
			add_obstacle(detail::cluster_label_bounds(placement_cluster.bounds,
													  label));
		}
	}
	auto router = std::optional<EdgeRouter>{};

	for (auto i = std::size_t{0}; i < edges.size(); ++i) {
		auto const &edge = edges[i];
		if (edge.from >= node_count or edge.to >= node_count) {
			continue;
		}
		auto route = std::vector<Point>{};
		auto target = Point{};
		if (edge.from == edge.to) {
			route = detail::self_loop_route(placement.nodes[edge.from]);
			if (route.empty()) {
				continue;
			}
			target = route.back();
		} else {
			auto const [source_face, target_face] = detail::faces_for(
				graph, options, edge.from, edge.to, ranks, placement.nodes);
			auto const start = starts[i];
			auto const end = ends[i];
			target = end;
			auto const local = padded.contains(start.x, start.y) and
							   padded.contains(end.x, end.y);
			if (local) {
				if (not router) {
					router.emplace(padded.width, padded.height, obstacles);
				}
				auto const start_direction =
					detail::face_direction(source_face);
				auto const end_direction =
					(detail::face_direction(target_face) + 2) % 4;
				auto const local_route = router->route(
					offset_point(start, padded), offset_point(end, padded),
					start_direction, end_direction);
				for (auto const &point : local_route) {
					route.push_back(
						Point{point.x + padded.x, point.y + padded.y});
				}
			}
			if (route.empty()) {
				route = elbow_route(start, end, source_face, target_face,
									options.flow);
			}
		}

		auto const clipped = clip_to_viewport(route, viewport, target);
		if (clipped.points.size() < 2) {
			continue;
		}
		auto scene_edge = GraphSceneEdge{};
		scene_edge.points = clipped.points;
		auto const default_head =
			graph.is_directed() ? GraphEdgeHead::ARROW : GraphEdgeHead::NONE;
		scene_edge.head = clipped.reaches_target
							  ? edge.head.value_or(default_head)
							  : GraphEdgeHead::NONE;
		scene_edge.tail = edge.tail.value_or(GraphEdgeHead::NONE);
		scene_edge.line = edge.line.value_or(GraphEdgeLine::SOLID);
		scene_edge.rounded = options.rounded_edges;
		scene_edge.label = detail::flatten_edge_label(edge.label);
		scene_edge.label_max_width = options.max_edge_label_width;
		scene_edge.source_node = node_scene_indices[edge.from];
		scene_edge.target_node = node_scene_indices[edge.to];
		scene_edge.color = detail::scene_edge_color(graph, options, edge);
		place_edge_label(scene_edge, result.scene.size);
		result.scene.edges.push_back(std::move(scene_edge));
		result.edge_indices.push_back(i);
	}

	// The placement is caller-supplied, so a stale cluster index is skipped;
	// a cluster box that intersects the window is translated like a node box.
	for (auto const &cluster : placement.clusters) {
		if (cluster.cluster >= graph.get_clusters().size() or
			not cluster.bounds.intersects(viewport)) {
			continue;
		}
		auto const origin =
			offset_point(Point{cluster.bounds.x, cluster.bounds.y}, viewport);
		auto const &model = graph.get_clusters()[cluster.cluster];
		auto scene_cluster = GraphSceneCluster{};
		scene_cluster.bounds = Rectangle{origin.x, origin.y, cluster.bounds.width,
										 cluster.bounds.height};
		scene_cluster.label = model.label.empty() ? model.id : model.label;
		result.scene.clusters.push_back(std::move(scene_cluster));
	}

	return result;
}

} // namespace tui::graph
