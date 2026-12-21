#pragma once

#include <tui++/Stroke.h>
#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphHighlight.h>
#include <tui++/graph/GraphLayout.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tui {
class ButtonGroup;
class Frame;
class GraphView;
class StatusBar;
}

namespace tui::app {

// The graph viewer window: a scrollable GraphView with the menu bar
// configuring label caps, node/edge shape and edge coloring.
class GraphApp {
public:
  ~GraphApp();

  static std::shared_ptr<GraphApp> build(graph::Graph graph, graph::LayoutOptions options,
                                         std::string backend);

  std::shared_ptr<Frame> get_frame() const {
    return this->frame;
  }

  void relayout();

  void set_backend(std::string next);

  std::optional<std::string> take_backend_request();

private:
  GraphApp();

  void build_ui();
  void set_node_shape(bool rounded);
  void set_highlight_sample(bool enabled);
  void apply_highlight_theme();
  GraphHighlight sample_highlight() const;

  graph::Graph graph;
  graph::LayoutOptions options;
  bool highlight_sample = false;
  Stroke highlight_node_stroke = Stroke::DOUBLE;
  Stroke highlight_edge_stroke = Stroke::HEAVY;
  bool dim_unhighlighted = false;
  bool highlight_style_customized = false;
  std::string backend;
  std::optional<std::string> requested_backend;
  std::shared_ptr<Frame> frame;
  std::shared_ptr<GraphView> view;
  std::shared_ptr<StatusBar> status;
  std::vector<std::shared_ptr<ButtonGroup>> groups;
};

}
