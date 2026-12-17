#pragma once

#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphPlacement.h>
#include <tui++/graph/GraphScene.h>

namespace tui::graph {

// Dagre-style layered layout: cycle breaking, edge-length ranks, label and
// edge dummy chains, barycenter crossing reduction, Brandes-Kopf horizontal
// compaction and routes through the dummy chain clipped to node shapes.
// place() stops before routing.
class LayeredLayout {
public:
	GraphPlacement place(Graph const &graph,
						 LayoutOptions const &options = {}) const;
	GraphScene layout(Graph const &graph,
					  LayoutOptions const &options = {}) const;
};

} // namespace tui::graph
