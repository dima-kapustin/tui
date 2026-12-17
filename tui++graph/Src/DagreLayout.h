#pragma once

#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphPlacement.h>
#include <tui++/graph/GraphScene.h>

#include <vector>

namespace tui::graph::detail {

// One continuous route in grid-cell units: x grows right and y grows down,
// with node boxes spanning [x, x + width] x [y, y + height].
struct DagreRoute {
  struct Point {
    double x = 0.0;
    double y = 0.0;
  };

  std::vector<Point> points;
  bool has_label = false;
  Point label_anchor { };
};

struct DagreOutput {
  std::vector<Rectangle> nodes;
  std::vector<std::size_t> ranks;
  std::vector<DagreRoute> routes;
  std::vector<GraphClusterPlacement> clusters;
  Dimension size;
};

// Lays a graph out with the dagre pipeline: cycle breaking, doubled minimum
// edge lengths, longest-path ranks tightened by edge-length cost, edge label
// dummy nodes, normalization into rank-adjacent dummy chains, barycenter
// crossing reduction, Brandes-Kopf horizontal compaction, and routes through
// the dummy chain clipped to the node shapes.
DagreOutput dagre_layout(Graph const &graph, LayoutOptions const &options,
                         std::vector<int> const &widths,
                         std::vector<int> const &heights);

}
