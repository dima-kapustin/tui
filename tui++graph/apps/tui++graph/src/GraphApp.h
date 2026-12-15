#pragma once

#include <tui++/graph/Graph.h>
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

namespace app {

// The graph viewer window: a scrollable GraphView with the menu bar
// configuring label caps, node/edge shape and edge coloring.
class GraphApp {
public:
  ~GraphApp();

  static std::shared_ptr<GraphApp> build(tui::graph::Graph graph, tui::graph::LayoutOptions options,
                                         std::string backend);

  std::shared_ptr<tui::Frame> get_frame() const {
    return this->frame;
  }

  void relayout();

  void set_backend(std::string next);

  std::optional<std::string> take_backend_request();

private:
  GraphApp();

  void build_ui();
  void set_node_shape(bool rounded);

  tui::graph::Graph graph;
  tui::graph::LayoutOptions options;
  std::string backend;
  std::optional<std::string> requested_backend;
  std::shared_ptr<tui::Frame> frame;
  std::shared_ptr<tui::GraphView> view;
  std::shared_ptr<tui::StatusBar> status;
  std::vector<std::shared_ptr<tui::ButtonGroup>> groups;
};

}
