#pragma once

#include <tui++/Color.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/Graph.h>

#include <vector>

namespace tui::graph {

enum class FlowDirection {
  DOWN,
  RIGHT,
};

enum class EdgeColorMode {
  NONE,
  SOURCE,
  TARGET,
};

struct LayoutOptions {
  FlowDirection flow = FlowDirection::DOWN;
  EdgeColorMode edge_color = EdgeColorMode::SOURCE;
  int max_node_label_width = 0;
  int max_edge_label_width = 0;
  bool rounded_nodes = false;
  bool rounded_edges = false;
  bool curved_edges = false;
  int node_hpad = 1;
  int node_spacing = 2;
  int layer_spacing = 3;
  std::vector<Color> palette { };
};

// The palette used when LayoutOptions::palette is empty.
std::vector<Color> default_graph_palette();

}
