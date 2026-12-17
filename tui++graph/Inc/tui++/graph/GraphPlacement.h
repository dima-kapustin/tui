#pragma once

#include <tui++/Dimension.h>
#include <tui++/Rectangle.h>

#include <cstddef>
#include <vector>

namespace tui::graph {

// One placed cluster boundary: its box in grid cells and the index of the
// graph cluster it encloses.
struct GraphClusterPlacement {
	Rectangle bounds;
	std::size_t cluster = 0;
};

// The layered placement without edge routing: one node box per graph node in
// graph node order, the placement canvas in grid cells, the layer rank of
// each node for face selection by the windowed layout, and the placed cluster
// boundaries.
struct GraphPlacement {
	std::vector<Rectangle> nodes;
	Dimension size;
	std::vector<std::size_t> ranks;
	std::vector<GraphClusterPlacement> clusters;
};

} // namespace tui::graph
