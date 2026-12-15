#pragma once

#include <tui++/Color.h>
#include <tui++/lookandfeel/ComponentUI.h>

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
  };

protected:
  Colors get_colors(Component const &c) const;

  static Color node_border_color(GraphSceneNode const &node, Colors const &colors);
  static Color node_background_color(GraphSceneNode const &node, Colors const &colors);
  static Color node_foreground_color(GraphSceneNode const &node, Colors const &colors);
  static Color edge_color(GraphSceneEdge const &edge, Colors const &colors);

  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
