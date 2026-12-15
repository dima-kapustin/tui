#pragma once

#include <tui++/Color.h>
#include <tui++/Stroke.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace tui {

// Scene node and edge indices to emphasize. A caller that displays a viewport
// maps its graph indices through WindowedScene::node_indices / edge_indices.
struct GraphHighlight {
  std::vector<std::size_t> nodes;
  std::vector<std::size_t> edges;

  bool empty() const {
    return this->nodes.empty() and this->edges.empty();
  }

  bool operator==(GraphHighlight const &) const = default;
};

// The look of highlighted nodes and edges. An unset color inherits the
// element's own scene color; when `dim_unhighlighted` is set and a highlight
// is active, elements outside it use `dim_color`.
struct GraphHighlightStyle {
  Stroke node_border_stroke = Stroke::DOUBLE;
  Stroke edge_stroke = Stroke::HEAVY;
  std::optional<Color> node_border_color;
  std::optional<Color> node_background_color;
  std::optional<Color> node_foreground_color;
  std::optional<Color> edge_color;
  std::optional<Color> edge_label_background_color;
  std::optional<Color> edge_label_foreground_color;
  bool dim_unhighlighted = false;
  Color dim_color = GRAY_COLOR;

  bool operator==(GraphHighlightStyle const &) const = default;
};

}
