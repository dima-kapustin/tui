#pragma once

#include <tui++/Color.h>
#include <tui++/Dimension.h>
#include <tui++/Point.h>
#include <tui++/Rectangle.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

// A node box and its label in grid units (one unit is one text cell).
//
//   - `label` holds the full text; `label_max_width` caps the displayed width
//     in cells (0 means no cap). A shortened line ends with GRAPH_LABEL_ELLIPSIS.
struct GraphSceneNode {
  Rectangle bounds;
  std::string label;
  int label_max_width = 0;
  bool rounded = false;
  std::optional<Color> border_color;
  std::optional<Color> background_color;
  std::optional<Color> foreground_color;
};

// One orthogonal edge route in grid units: `points` are the cell coordinates
// of the route, the first cell outside the source box and the last outside
// the target box. A label sits on a pill around `label_position` (the text's
// top-left cell); the pill adds GRAPH_EDGE_LABEL_PADDING cells on each side.
struct GraphSceneEdge {
  std::vector<Point> points;
  bool arrow = true;
  bool rounded = false;
  std::optional<Color> color;
  std::string label;
  Point label_position { };
  int label_max_width = 0;
  // Scene-node indices of the route's endpoints. Unset when the scene has no
  // topology or, in a windowed scene, when an endpoint is outside the window.
  std::optional<std::size_t> source_node;
  std::optional<std::size_t> target_node;
};

struct GraphScene {
  std::vector<GraphSceneNode> nodes;
  std::vector<GraphSceneEdge> edges;
  Dimension size;
  // Whether edges run from source_node to target_node; an undirected scene is
  // traversable in both directions.
  bool directed = true;
};

// The trailing glyph of a shortened label; it occupies one cell.
constexpr char32_t GRAPH_LABEL_ELLIPSIS = U'»';
constexpr int GRAPH_EDGE_LABEL_PADDING = 1;

struct ElidedLabel {
  std::string text;
  int width = 0; // visible cells, including the ellipsis cell when truncated
  bool truncated = false;
};

// Fits one line into `max_width` cells (0 or less means no limit). A shortened
// line reserves one cell for GRAPH_LABEL_ELLIPSIS and cuts on a grapheme
// boundary.
ElidedLabel elide_label(std::string_view text, int max_width);

// The display width of a single line in cells.
int label_glyph_width(std::string_view text);

std::vector<std::string_view> split_label_lines(std::string_view label);

// The widest displayed line of `label`, after eliding every line with the
// same cap.
int graph_label_width(std::string_view label, int max_width);

bool graph_label_truncated(std::string_view label, int max_width);

bool graph_node_label_truncated(GraphSceneNode const &node);
bool graph_edge_label_truncated(GraphSceneEdge const &edge);

Rectangle graph_edge_label_bounds(GraphSceneEdge const &edge);
Rectangle graph_node_expanded_bounds(GraphSceneNode const &node);
Rectangle graph_edge_label_expanded_bounds(GraphSceneEdge const &edge);

// One rendered label line in grid cells. `expanded` lays out the full label
// as the hover overlay does, ignoring the label width caps.
struct GraphLabelLine {
  ElidedLabel elided;
  Point position { };
};

std::vector<GraphLabelLine> graph_node_label_lines(GraphSceneNode const &node, bool expanded = false);
std::vector<GraphLabelLine> graph_edge_label_lines(GraphSceneEdge const &edge, bool expanded = false);

}
