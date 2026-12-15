#pragma once

#include <tui++/graph/GraphScene.h>
#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphLayout.h>

namespace tui::graph {

// Layered (Sugiyama-shaped) layout: cycle breaking, longest-path ranks,
// barycenter crossing reduction, centred layer coordinates, port allocation
// and orthogonal grid routing.
class LayeredLayout {
public:
  GraphScene layout(Graph const &graph, LayoutOptions const &options = { }) const;
};

}
