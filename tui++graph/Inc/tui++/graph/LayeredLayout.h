#pragma once

#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphPlacement.h>
#include <tui++/graph/GraphScene.h>

namespace tui::graph {

// Layered (Sugiyama-shaped) layout: cycle breaking, longest-path ranks,
// barycenter crossing reduction, centred layer coordinates, port allocation
// and orthogonal grid routing. place() stops before ports and routing.
class LayeredLayout {
public:
	GraphPlacement place(Graph const &graph,
						 LayoutOptions const &options = {}) const;
	GraphScene layout(Graph const &graph,
					  LayoutOptions const &options = {}) const;
};

} // namespace tui::graph
