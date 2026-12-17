#pragma once

#include <tui++/Color.h>
#include <tui++/Stroke.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>

namespace tui {
class Graphics;
class GraphView;
struct GraphSceneEdge;
struct GraphSceneNode;
}

namespace tui::laf {

// Text look of a GraphView: node boxes and labels are drawn in cells, and
// every edge route is merged into one glyph grid so shared cells resolve to
// the right box-drawing junction (`┼`, `├`, ...). The scene coordinates are
// grid units, one per text cell.
class GraphViewUI: public ComponentUI {
public:
  void install_ui(std::shared_ptr<Component> const &c) override;

  std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

public:
  struct Colors {
    Color background;
    Color foreground;
    Color node_border;
    Color node_background;
    Color node_foreground;
    Color edge;
    Color edge_overlap;
    Color ellipsis;
    Color hover_background;
    Color hover_border;
    Color edge_label_background;
    Color selection_background;
    Color selection_foreground;
    std::array<std::optional<Color>, 8> palette;
    Color cluster_background;
    Color cluster_border;
    Color cluster_foreground;
  };

  struct NodeLook {
    Stroke border_stroke = Stroke::LIGHT;
    Color border;
    Color background;
    Color foreground;
  };

  struct EdgeLook {
    Stroke stroke = Stroke::LIGHT;
    Color color;
    Color label_background;
    Color label_foreground;
    bool highlighted = false;
    bool dimmed = false;
  };

protected:
  Colors get_colors(Component const &c) const;
  GraphHighlightStyle get_highlight_style(Component const &c) const;

  static Color node_border_color(GraphSceneNode const &node, Colors const &colors);
  static Color node_background_color(GraphSceneNode const &node, Colors const &colors);
  static Color node_foreground_color(GraphSceneNode const &node, Colors const &colors);
  static Color edge_color(GraphSceneEdge const &edge, Colors const &colors);

  NodeLook node_look(GraphView const &view, GraphSceneNode const &node, std::size_t index,
                     Colors const &colors, GraphHighlightStyle const &highlight) const;
  EdgeLook edge_look(GraphView const &view, GraphSceneEdge const &edge, std::size_t index,
                     Colors const &colors, GraphHighlightStyle const &highlight) const;

  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
