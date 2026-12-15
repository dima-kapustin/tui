#pragma once

#include <tui++/graph/Graph.h>

#include <string>
#include <string_view>

namespace tui::graph {

struct DotLoadResult {
  Graph graph;
  std::string error;

  bool ok() const {
    return this->error.empty();
  }
};

// Parses a Graphviz DOT graph: `digraph`/`graph`, node and edge statements
// (chains `a -> b -> c` included), `label`, `color`, `weight` and `shape`
// attributes, quoted ids and comments. Unsupported attributes are ignored.
DotLoadResult parse_dot(std::string_view text);

}
