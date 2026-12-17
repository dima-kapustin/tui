#pragma once

#include <tui++/Color.h>
#include <tui++/Dimension.h>
#include <tui++/Point.h>
#include <tui++/Rectangle.h>
#include <tui++/Stroke.h>
#include <tui++/graph/GraphScene.h>

#include <optional>
#include <string>
#include <vector>

namespace tui::mermaid {

// The outline a diagram box is painted with.
enum class DiagramBoxShape {
  RECT,
  ROUNDED,
  DIAMOND,
  CIRCLE,
  HEXAGON,
  CYLINDER,
  PARALLELOGRAM,
  STADIUM,
  NOTE,
  FRAME,
  ACTIVATION,
};

// A diagram element in text cells: one border box with centred text and an
// optional title drawn on the top border (frames, notes, participants).
struct DiagramBox {
  Rectangle bounds;
  DiagramBoxShape shape = DiagramBoxShape::RECT;
  std::string text; // '\n'-separated lines
  std::string title;
  bool title_left = true;
  std::optional<Color> border_color;
  std::optional<Color> fill_color;
  std::optional<Color> foreground_color;
  // Palette index for a tinted outline/fill (sequence participants); -1 none.
  int palette = -1;
  // Text size relative to the document font; 1.0 uses the document face.
  double font_scale = 1.0;
  // Fill with the solid palette color instead of its tint (an active or
  // critical gantt bar).
  bool solid = false;
  Stroke border_stroke = Stroke::LIGHT;
};

// One orthogonal connector: a polyline in cells with optional end markers and
// a label pill at label_position.
struct DiagramLine {
  std::vector<Point> points;
  GraphEdgeHead head = GraphEdgeHead::NONE;
  GraphEdgeHead tail = GraphEdgeHead::NONE;
  GraphEdgeLine style = GraphEdgeLine::SOLID;
  std::optional<Color> color;
  std::string label;
  Point label_position;
  // Sequence messages paint above the activation bars; other lines sit
  // under the boxes so a box clips the line at its border.
  bool over_boxes = false;
  // A line end that meets an activation bar reaches its edge instead of the
  // lifeline cell centre: the head marker extends half a cell and the tail is
  // trimmed half a cell.
  bool head_at_edge = false;
  bool tail_at_edge = false;
  // Sequence lifelines use the softer lifeline color.
  bool lifeline = false;
  // Gantt grid lines use the grid color.
  bool grid = false;
  // Palette index into the scene palette when no explicit color is set.
  int palette = -1;
  // A two-point connector bows into a gentle curve instead of a straight
  // segment; drawn underneath the boxes, which clip it at their borders.
  bool curved = false;
};

// A filled cell rectangle: bars, chart rasters and highlight bands. palette
// selects DiagramView.PaletteColor<N> when no explicit color is set.
struct DiagramFill {
  Rectangle bounds;
  int palette = -1;
  std::optional<Color> color;
  // Overlay fills blend a palette tint with `opacity` over what is already
  // painted; the delegate draws them after the lines and before the boxes.
  bool overlay = false;
  double opacity = 1.0;
  // Legend color chips are inset from their cell so adjacent chips do not
  // touch; the delegate sizes the inset from the cell metrics.
  bool swatch = false;
};

// A free text label at a cell position. A nonzero `width` or `height` centers
// the text in a cell box of that size starting at `position`.
struct DiagramLabel {
  Point position;
  std::string text;
  bool bold = false;
  std::optional<Color> foreground;
  double font_scale = 1.0;
  int width = 0;
  int height = 0;
  bool axis = false;
};

// One pie slice: its share of the circle (slices run clockwise from 12
// o'clock) and the palette index for its fill.
struct DiagramSlice {
  double fraction = 0;
  int palette = 0;
};

// A pie chart disc centred on the centre of cell `center` with radii in
// cells. The delegate paints the wedges, the outer ring and the separators;
// slice percentages and the legend are ordinary labels and fills.
struct DiagramPie {
  Point center;
  double radius_x = 0;
  double radius_y = 0;
  std::vector<DiagramSlice> slices;
};

// Which palette a scene's palette indices resolve through: the diagram
// accents (DiagramView.PaletteColor<N>) or the categorical palette shared
// with graph-family diagrams (GraphView.PaletteColor<N>), used by pie charts.
enum class DiagramPalette {
  DIAGRAM,
  GRAPH,
};

// The whole scene of one non-graph diagram, in text cells. DiagramView paints
// it through Graphics on both backends.
struct DiagramScene {
  Dimension size;
  DiagramPalette palette = DiagramPalette::DIAGRAM;
  std::vector<DiagramBox> boxes;
  std::vector<DiagramLine> lines;
  std::vector<DiagramFill> fills;
  std::vector<DiagramLabel> labels;
  std::vector<DiagramPie> pies;
};

}
