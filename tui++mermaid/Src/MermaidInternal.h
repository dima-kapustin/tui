#pragma once

#include <tui++/Color.h>
#include <tui++/graph/Graph.h>
#include <tui++/graph/GraphLayout.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/mermaid/DiagramScene.h>

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui::mermaid::detail {

// One parsed graph-family diagram before layout: the model and the options
// its header selected.
struct GraphResult {
  graph::Graph graph;
  graph::LayoutOptions options;
  bool ok = false;
};

// The preprocessed block: comments, directives, frontmatter and the title
// line removed; `lines` keeps leading indentation for the nesting grammars
// (mindmap, treemap, kanban).
struct Source {
  std::vector<std::string> lines;
  std::string title;
};

Source preprocess(std::string_view text);

std::string_view trim(std::string_view text);
std::string_view first_token_of(std::string_view text);
std::string lower(std::string_view text);
std::string strip_quotes(std::string_view text);

std::vector<std::string> split_commas(std::string_view text);
std::optional<Color> parse_color(std::string_view token);
// Expands mermaid escapes: `<br/>` to a newline, #code; entities and a
// markdown string's surrounding backticks.
std::string render_label(std::string_view text);
// Splits a label into lines no wider than `width` cells, breaking on spaces.
std::vector<std::string> wrap_label(std::string_view text, int width);

// Graph helpers: a node with the shape mapping of the diagram family and an
// edge from its mermaid connector token (`-->`, `---`, `-.->`, `==>`, ...).
std::size_t add_node(graph::Graph &graph, std::string const &id, std::string const &label,
                     std::optional<graph::NodeShape> shape = std::nullopt,
                     std::optional<Color> color = std::nullopt);
std::size_t add_edge(graph::Graph &graph, std::size_t from, std::size_t to, std::string_view connector,
                     std::string label = { });
void apply_color(graph::Graph &graph, std::string_view style, std::string const &node_id);
std::shared_ptr<GraphScene const> layout_graph(GraphResult result);

std::optional<GraphResult> parse_flowchart(Source const &source);
std::optional<GraphResult> parse_class(Source const &source);
std::optional<GraphResult> parse_state(Source const &source);
std::optional<GraphResult> parse_er(Source const &source);
std::optional<GraphResult> parse_requirement(Source const &source);
std::optional<GraphResult> parse_c4(Source const &source);
std::optional<GraphResult> parse_git(Source const &source);
std::optional<GraphResult> parse_block_diagram(Source const &source);
std::optional<GraphResult> parse_architecture(Source const &source);

std::optional<DiagramScene> parse_sequence(Source const &source);
std::optional<DiagramScene> parse_gantt(Source const &source);
std::optional<DiagramScene> parse_timeline(Source const &source);
std::optional<DiagramScene> parse_journey(Source const &source);
std::optional<DiagramScene> parse_mindmap(Source const &source);
std::optional<DiagramScene> parse_pie(Source const &source);
std::optional<DiagramScene> parse_quadrant(Source const &source);
std::optional<DiagramScene> parse_xychart(Source const &source);
std::optional<DiagramScene> parse_radar(Source const &source);
std::optional<DiagramScene> parse_sankey(Source const &source);
std::optional<DiagramScene> parse_treemap(Source const &source);
std::optional<DiagramScene> parse_kanban(Source const &source);
std::optional<DiagramScene> parse_packet(Source const &source);

struct ParseOutcome {
  std::shared_ptr<GraphScene const> graph;
  std::shared_ptr<DiagramScene const> scene;
};

ParseOutcome parse_mermaid(std::string_view text);

}
