#pragma once

#include <tui++/Rectangle.h>
#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphPlacement.h>
#include <tui++/graph/GraphScene.h>

#include <cstddef>
#include <vector>

namespace tui::graph {

// A viewport-sized slice of a placed graph. The mapping arrays point from each
// scene node or edge back to the corresponding Graph entry.
struct WindowedScene {
	GraphScene scene;
	std::vector<std::size_t> node_indices;
	std::vector<std::size_t> edge_indices;
};

class WindowedLayout {
public:
	WindowedScene layout(Graph const &graph, GraphPlacement const &placement,
						 LayoutOptions const &options,
						 Rectangle viewport) const;
};

} // namespace tui::graph
