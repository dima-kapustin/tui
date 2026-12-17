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

// The outline a node box is painted with; the graph model's NodeShape is this
// enum, so a model shape reaches the delegates without conversion.
enum class GraphNodeShape {
  SQUARE,
  ROUNDED,
  DIAMOND,
  CIRCLE,
  HEXAGON,
  CYLINDER,
  PARALLELOGRAM,
  STADIUM,
};

// The marker at one end of an edge route. NONE leaves the end plain.
enum class GraphEdgeHead {
  NONE,
  ARROW,
  CIRCLE,
  CROSS,
};

// The line an edge route is drawn with. INVISIBLE keeps the route for layout
// and labels but paints no stroke.
enum class GraphEdgeLine {
  SOLID,
  DASHED,
  DOTTED,
  THICK,
  INVISIBLE,
};

// A node box and its label in grid units (one unit is one text cell).
//
//   - `label` holds the full text; `label_max_width` caps the displayed width
//     in cells (0 means no cap). A shortened line ends with GRAPH_LABEL_ELLIPSIS.
//   - `shape` picks the outline the delegate paints; the label box is the
//     bounds inset by one cell on every shape.
struct GraphSceneNode {
  Rectangle bounds;
  std::string label;
  int label_max_width = 0;
  GraphNodeShape shape = GraphNodeShape::SQUARE;
  std::optional<Color> border_color;
  std::optional<Color> background_color;
  std::optional<Color> foreground_color;
  // Palette index into GraphView.PaletteColor<N> (wrapping by the delegate's
  // palette size); a node with an index takes a palette border and a tinted
  // background unless an explicit color overrides it. -1 uses the theme
  // node colors.
  int palette = -1;
};

// One edge route in grid units: `points` are the routed cell coordinates from
// the source outline to the target outline, including any label or bend
// waypoints. A label sits on a pill around `label_position` (the text's
// top-left cell); the pill adds GRAPH_EDGE_LABEL_PADDING cells on each side.
// `head` marks the target end and `tail` the source end.
struct GraphSceneEdge {
  std::vector<Point> points;
  GraphEdgeHead head = GraphEdgeHead::ARROW;
  GraphEdgeHead tail = GraphEdgeHead::NONE;
  GraphEdgeLine line = GraphEdgeLine::SOLID;
  bool rounded = false;
  // Curved connectors paint a uniform cubic B-spline through the route
  // points (two points stay straight); cell delegates draw a rounded
  // 4-connected approximation of the sampled path.
  bool curved = false;
  std::optional<Color> color;
  std::string label;
  Point label_position { };
  int label_max_width = 0;
  // Scene-node indices of the route's endpoints. Unset when the scene has no
  // topology or, in a windowed scene, when an endpoint is outside the window.
  std::optional<std::size_t> source_node;
  std::optional<std::size_t> target_node;
};

// A named boundary around a group of nodes (a subgraph). The bounds enclose
// the member boxes; the label sits centred on the top border row. The
// delegates paint it in the view's edge color.
struct GraphSceneCluster {
  Rectangle bounds;
  std::string label;
};

struct GraphScene {
  std::vector<GraphSceneNode> nodes;
  std::vector<GraphSceneEdge> edges;
  std::vector<GraphSceneCluster> clusters;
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
