#pragma once

#include <tui++/Rectangle.h>
#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphScene.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::graph::detail {

enum Face {
	FACE_NORTH = 0,
	FACE_EAST = 1,
	FACE_SOUTH = 2,
	FACE_WEST = 3,
};

// Sanitises the geometry and palette values shared by the full and windowed
// layouts.
LayoutOptions normalized_options(LayoutOptions options);

std::string display_label(Graph const &graph, std::size_t index);
std::string flatten_edge_label(std::string_view label);

// The initial layer ranks used by the placement.
std::vector<std::size_t> initial_ranks(Graph const &graph);

std::pair<Face, Face> faces_for(Graph const &graph,
								LayoutOptions const &options, std::size_t from,
								std::size_t to,
								std::vector<std::size_t> const &ranks,
								std::vector<Rectangle> const &boxes);
int face_direction(Face face);
void assign_ports(Graph const &graph, LayoutOptions const &options,
				  std::vector<std::size_t> const &ranks,
				  std::vector<Rectangle> const &boxes,
				  std::vector<Point> &starts, std::vector<Point> &ends);
// The label cells painted inside a cluster's top border; edge routing keeps
// clear of them so a route never disappears under the title.
Rectangle cluster_label_bounds(Rectangle const &bounds, std::string_view label);
std::vector<Point> self_loop_route(Rectangle const &box);

GraphSceneNode make_scene_node(Graph const &graph, LayoutOptions const &options,
							   std::size_t index, Rectangle const &bounds,
							   std::string const &label);
std::optional<Color> scene_edge_color(Graph const &graph,
									  LayoutOptions const &options,
									  Edge const &edge);

} // namespace tui::graph::detail
