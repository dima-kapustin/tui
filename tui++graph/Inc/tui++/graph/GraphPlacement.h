#pragma once

#include <tui++/Dimension.h>
#include <tui++/Rectangle.h>

#include <cstddef>
#include <vector>

namespace tui::graph {

// The layered placement without edge routing: one node box per graph node in
// graph node order, the placement canvas in grid cells, and the layer rank of
// each node for face selection by the windowed layout.
struct GraphPlacement {
	std::vector<Rectangle> nodes;
	Dimension size;
	std::vector<std::size_t> ranks;
};

} // namespace tui::graph
