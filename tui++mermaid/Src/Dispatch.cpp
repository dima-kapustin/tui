#include "MermaidInternal.h"

namespace tui::mermaid::detail {

ParseOutcome parse_mermaid(std::string_view text) {
  auto const source = preprocess(text);
  if (source.lines.empty()) {
    return { };
  }
  auto const keyword = first_token_of(trim(source.lines[0]));
  auto graph_outcome = [&](std::optional<GraphResult> result) -> ParseOutcome {
    if (not result) {
      return { };
    }
    auto scene = layout_graph(std::move(*result));
    if (not scene) {
      return { };
    }
    return { std::move(scene), { } };
  };
  auto scene_outcome = [&](std::optional<DiagramScene> scene) -> ParseOutcome {
    if (not scene or scene->size.empty()) {
      return { };
    }
    return { { }, std::make_shared<DiagramScene const>(std::move(*scene)) };
  };

  if (keyword == "flowchart" or keyword == "graph") {
    return graph_outcome(parse_flowchart(source));
  }
  if (keyword == "sequenceDiagram" or keyword == "zenuml") {
    return scene_outcome(parse_sequence(source));
  }
  if (keyword == "classDiagram" or keyword == "classDiagram-v2") {
    return graph_outcome(parse_class(source));
  }
  if (keyword == "stateDiagram" or keyword == "stateDiagram-v2") {
    return graph_outcome(parse_state(source));
  }
  if (keyword == "erDiagram") {
    return graph_outcome(parse_er(source));
  }
  if (keyword == "requirementDiagram") {
    return graph_outcome(parse_requirement(source));
  }
  if (keyword.starts_with("C4")) {
    return graph_outcome(parse_c4(source));
  }
  if (keyword == "gitGraph") {
    return graph_outcome(parse_git(source));
  }
  if (keyword == "block-beta") {
    return graph_outcome(parse_block_diagram(source));
  }
  if (keyword == "architecture-beta" or keyword == "architecture") {
    return graph_outcome(parse_architecture(source));
  }
  if (keyword == "gantt") {
    return scene_outcome(parse_gantt(source));
  }
  if (keyword == "timeline") {
    return scene_outcome(parse_timeline(source));
  }
  if (keyword == "journey") {
    return scene_outcome(parse_journey(source));
  }
  if (keyword == "mindmap") {
    return scene_outcome(parse_mindmap(source));
  }
  if (keyword == "pie") {
    return scene_outcome(parse_pie(source));
  }
  if (keyword == "quadrantChart") {
    return scene_outcome(parse_quadrant(source));
  }
  if (keyword == "xychart-beta" or keyword == "xychart") {
    return scene_outcome(parse_xychart(source));
  }
  if (keyword == "radar-beta" or keyword == "radar") {
    return scene_outcome(parse_radar(source));
  }
  if (keyword == "sankey-beta" or keyword == "sankey") {
    return scene_outcome(parse_sankey(source));
  }
  if (keyword == "treemap-beta" or keyword == "treemap") {
    return scene_outcome(parse_treemap(source));
  }
  if (keyword == "kanban") {
    return scene_outcome(parse_kanban(source));
  }
  if (keyword == "packet-beta" or keyword == "packet") {
    return scene_outcome(parse_packet(source));
  }
  return { };
}

}
