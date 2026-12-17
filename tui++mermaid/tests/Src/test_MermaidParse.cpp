// Exercises the mermaid grammar and layouts through detail::parse_mermaid:
// every diagram family parses into a graph scene or a diagram scene, and the
// flowchart spellings map to shapes, markers, line styles, styles and
// clusters. Input the parser declines returns an empty outcome (the block
// stays a code fence).
#include "MermaidInternal.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace tui;
using namespace tui::mermaid;
using namespace tui::mermaid::detail;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

// The scene of one graph-family source, or a crash when it did not parse.
std::shared_ptr<GraphScene const> graph_of(std::string_view text) {
  auto outcome = parse_mermaid(text);
  if (not outcome.graph) {
    std::fprintf(stderr, "graph_of failed for:\n%.*s\n", int(text.size()), text.data());
  }
  CHECK(outcome.graph != nullptr);
  return outcome.graph;
}

// The scene of one diagram-family source, or a crash when it did not parse.
std::shared_ptr<DiagramScene const> scene_of(std::string_view text) {
  auto outcome = parse_mermaid(text);
  if (not outcome.scene) {
    std::fprintf(stderr, "scene_of failed for:\n%.*s\n", int(text.size()), text.data());
  }
  CHECK(outcome.scene != nullptr);
  return outcome.scene;
}

bool declined(std::string_view text) {
  auto outcome = parse_mermaid(text);
  return outcome.graph == nullptr and outcome.scene == nullptr;
}

}

void test_MermaidParse() {
  std::fprintf(stderr, "test_MermaidParse: mermaid grammar across diagram families\n");

  // ---- flowchart: shapes, connectors, labels ----
  auto flow = graph_of(R"(
flowchart TD
  A[Square] --> B(Rounded)
  B -.-> C((Circle))
  C ==> D{Diamond}
  D -- yes --> E[/Parallelogram/]
  E -->|no| F{{Hexagon}}
  F --o G[(Cylinder)]
  G --x H([Stadium])
  H <--> A
)");
  CHECK(flow->nodes.size() == 8);
  CHECK((flow->nodes[0].shape == GraphNodeShape::SQUARE));
  CHECK((flow->nodes[1].shape == GraphNodeShape::ROUNDED));
  CHECK((flow->nodes[2].shape == GraphNodeShape::CIRCLE));
  CHECK((flow->nodes[3].shape == GraphNodeShape::DIAMOND));
  CHECK((flow->nodes[4].shape == GraphNodeShape::PARALLELOGRAM));
  CHECK((flow->nodes[5].shape == GraphNodeShape::HEXAGON));
  CHECK((flow->nodes[6].shape == GraphNodeShape::CYLINDER));
  CHECK((flow->nodes[7].shape == GraphNodeShape::STADIUM));
  CHECK((flow->nodes[0].label == "Square"));
  CHECK(flow->edges.size() == 8);
  CHECK((flow->edges[0].head == GraphEdgeHead::ARROW));
  CHECK((flow->edges[0].line == GraphEdgeLine::SOLID));
  CHECK((flow->edges[1].line == GraphEdgeLine::DOTTED));
  CHECK((flow->edges[2].line == GraphEdgeLine::THICK));
  CHECK((flow->edges[3].label == "yes"));
  CHECK((flow->edges[4].label == "no"));
  CHECK((flow->edges[5].head == GraphEdgeHead::CIRCLE));
  CHECK((flow->edges[6].head == GraphEdgeHead::CROSS));
  CHECK((flow->edges[7].head == GraphEdgeHead::ARROW));
  CHECK((flow->edges[7].tail == GraphEdgeHead::ARROW));
  CHECK((flow->nodes[0].palette == 0));
  CHECK((flow->nodes[1].palette == 1));
  CHECK(not flow->nodes[0].border_color.has_value());
  CHECK(not flow->edges[0].color.has_value());
  CHECK(flow->edges[0].curved);

  // Chains and `&` groups produce every pairwise edge.
  auto chain = graph_of("graph LR\n A --> B --> C\n D & E --> F\n");
  CHECK(chain->nodes.size() == 6);
  CHECK(chain->edges.size() == 4);

  // A hidden connector keeps its route out of the paint.
  auto hidden = graph_of("graph TD\n A ~~~ B\n");
  CHECK(hidden->edges.size() == 1);
  CHECK((hidden->edges[0].line == GraphEdgeLine::INVISIBLE));

  // ---- flowchart: subgraphs, comments, directives, styles ----
  auto grouped = graph_of(R"(
%%{init: {'theme': 'dark'}}%%
---
title: ignored
---
graph TB
  %% a comment
  subgraph Outer [Outer box]
    A[One] --> B[Two]
    subgraph Inner
      C[Three]
    end
  end
  B --> C
  classDef hot fill:#ff0000
  class A hot
  style B fill:#00ff00
  linkStyle 1 stroke:#0000ff
)");
  CHECK(grouped->clusters.size() == 2);
  CHECK((grouped->clusters[0].label == "Outer box"));
  CHECK((grouped->clusters[1].label == "Inner"));
  CHECK(grouped->nodes[0].border_color.has_value());
  CHECK((*grouped->nodes[0].border_color == Color { 255, 0, 0 }));
  CHECK((*grouped->nodes[1].border_color == Color { 0, 255, 0 }));
  CHECK((grouped->nodes[2].palette == 2));
  CHECK((grouped->edges[1].color == Color { 0, 0, 255 }));

  // ---- class diagram ----
  auto klass = graph_of(R"(
classDiagram
  class Animal {
    +String name
    +eat()
  }
  <<interface>> Animal
  Animal <|-- Duck : inherits
  Animal o-- Egg
  Animal --> Owner
)");
  CHECK(klass->nodes.size() >= 3);
  CHECK(klass->edges.size() == 3);
  CHECK((klass->edges[0].head == GraphEdgeHead::ARROW));
  CHECK((klass->edges[0].label == "inherits"));
  CHECK((klass->edges[1].tail == GraphEdgeHead::CIRCLE));
  CHECK((klass->nodes[0].label.find("eat()") != std::string::npos));

  // ---- state diagram ----
  auto state = graph_of(R"(
stateDiagram-v2
  [*] --> Idle
  Idle --> Running : start
  state Composite {
    Inside --> Deeper
  }
  Running --> [*]
)");
  CHECK(state->edges.size() == 4);
  CHECK(state->clusters.size() == 1);
  CHECK((state->clusters[0].label == "Composite"));
  CHECK((state->edges[1].label == "start"));

  // ---- ER diagram ----
  auto er = graph_of(R"(
erDiagram
  CUSTOMER {
    string name PK
    string email
  }
  CUSTOMER ||--o{ ORDER : places
  ORDER }|..|{ LINE : contains
)");
  CHECK(er->nodes.size() == 3);
  CHECK(er->edges.size() == 2);
  CHECK((er->edges[0].label == "places"));
  CHECK((er->edges[0].line == GraphEdgeLine::SOLID));
  CHECK((er->edges[1].line == GraphEdgeLine::DOTTED));
  CHECK((er->nodes[0].label.find("email") != std::string::npos));

  // ---- requirement diagram ----
  auto requirement = graph_of(R"(
requirementDiagram
  requirement test_req {
    id: 1
    text: the test text
    risk: high
    verifymethod: test
  }
  element test_entity {
    type: simulation
  }
  test_entity - satisfies -> test_req
)");
  CHECK(requirement->nodes.size() == 2);
  CHECK(requirement->edges.size() == 1);
  CHECK((requirement->edges[0].label == "satisfies"));

  // ---- C4 ----
  auto c4 = graph_of(R"(
C4Context
  title System Context diagram
  Person(user, "User", "A user")
  System_Boundary(b, "Bank") {
    System(bank, "Bank System", "Core")
  }
  Rel(user, bank, "Uses")
)");
  CHECK(c4->nodes.size() == 2);
  CHECK(c4->clusters.size() == 1);
  CHECK((c4->edges[0].label == "Uses"));

  // ---- git graph ----
  auto git = graph_of(R"(
gitGraph
  commit id: "init"
  branch develop
  commit id: "feature"
  checkout main
  merge develop tag: "v1"
)");
  CHECK(git->nodes.size() == 3);
  CHECK(git->edges.size() == 3);

  // ---- block-beta ----
  auto blocks = graph_of(R"(
block-beta
  columns 3
  a["Alpha"] b["Beta"]
  a --> b
  block:group["Group"]
    c["Gamma"]
  end
)");
  CHECK(blocks->nodes.size() == 3);
  CHECK(blocks->edges.size() == 1);
  CHECK(blocks->clusters.size() == 1);

  // ---- architecture-beta ----
  auto architecture = graph_of(R"(
architecture-beta
  group api(cloud)[API]
  service db(database)[Database] in api
  service server(server)[Server] in api
  db:L -- R:server
)");
  CHECK(architecture->nodes.size() == 2);
  CHECK(architecture->edges.size() == 1);
  CHECK(architecture->clusters.size() == 1);

  // ---- sequence diagram ----
  auto sequence = scene_of(R"(
sequenceDiagram
  title Demo
  autonumber
  participant A as Alice
  actor B as Bob
  A->>+B: Hello
  B-->>-A: Hi
  Note over A,B: a note
  alt is sick
    A->>B: not good
  else is well
    A->>B: good
  end
  loop every minute
    A->>A: self
  end
)");
  CHECK(not sequence->boxes.empty());
  CHECK(not sequence->lines.empty());
  CHECK(not sequence->labels.empty());
  CHECK(not sequence->size.empty());
  // The participant boxes, the note and the two frames.
  auto frames = 0;
  for (auto const &box : sequence->boxes) {
    if (box.shape == DiagramBoxShape::FRAME) {
      ++frames;
    }
  }
  CHECK(frames == 2);
  auto note_found = false;
  for (auto const &box : sequence->boxes) {
    note_found = note_found or box.shape == DiagramBoxShape::NOTE;
  }
  CHECK(note_found);
  auto numbered = false;
  for (auto const &line : sequence->lines) {
    numbered = numbered or line.label.starts_with("1. ");
  }
  CHECK(numbered);

  // `Note over A,B` resolves the declared ids instead of adding lowercase
  // duplicates, and the note sits between the two participant columns.
  Rectangle alice_box { };
  Rectangle bob_box { };
  Rectangle note_box { };
  auto alice_boxes = 0;
  auto bob_boxes = 0;
  for (auto const &box : sequence->boxes) {
    if (box.shape == DiagramBoxShape::NOTE) {
      note_box = box.bounds;
    } else if (box.text == "Alice") {
      alice_box = box.bounds;
      ++alice_boxes;
    } else if (box.text == "Bob") {
      bob_box = box.bounds;
      ++bob_boxes;
    } else if (box.text == "a" or box.text == "b") {
      CHECK(false);
    }
  }
  // Each participant appears at the top and repeated at the bottom.
  CHECK(alice_boxes == 2 and bob_boxes == 2);
  auto const twice_centre = [](Rectangle const &r) { return 2 * r.x + r.width; };
  CHECK(std::abs(twice_centre(note_box) - (twice_centre(alice_box) + twice_centre(bob_box)) / 2) <= 1);
  CHECK(note_box.x < alice_box.x or note_box.width >= bob_box.x - alice_box.x);

  // The alt frame keeps its body visible: messages paint above the boxes
  // while the lifelines sit under them.
  auto has_over_line = false;
  auto has_under_line = false;
  for (auto const &line : sequence->lines) {
    if (line.over_boxes) {
      has_over_line = true;
    } else {
      has_under_line = true;
    }
  }
  CHECK(has_over_line and has_under_line);
  auto has_edge_head = false;
  for (auto const &line : sequence->lines) {
    if (line.head_at_edge) {
      has_edge_head = true;
    }
  }
  CHECK(has_edge_head);
  auto has_tail_edge = false;
  auto has_activation = false;
  for (auto const &line : sequence->lines) {
    has_tail_edge = has_tail_edge or line.tail_at_edge;
  }
  for (auto const &box : sequence->boxes) {
    has_activation = has_activation or box.shape == DiagramBoxShape::ACTIVATION;
  }
  CHECK(has_tail_edge);
  CHECK(has_activation);

  // ---- zenuml adapter ----
  auto zen = scene_of("zenuml\n  A->B: hello\n  B-->A: reply\n");
  CHECK(zen->lines.size() >= 2);

  // ---- gantt ----
  auto gantt = scene_of(R"(
gantt
  title A Gantt Diagram
  dateFormat YYYY-MM-DD
  section Section
    A task           :a1, 2024-01-01, 30d
    A second task    :after a1, 20d
  section Another
    Task in another  :2024-01-12, 12d
    Milestone        : milestone, 2024-01-25, 0d
    Crit task        : crit, active, 2024-01-26, 5d
)");
  CHECK(gantt->fills.size() == 2);
  CHECK((gantt->fills[0].overlay and gantt->fills[0].palette == 1));
  CHECK((gantt->fills[1].overlay and gantt->fills[1].palette == 0));
  CHECK(gantt->boxes.size() == 5);
  CHECK((gantt->boxes[0].shape == DiagramBoxShape::ROUNDED));
  CHECK(gantt->boxes[0].palette == 1);
  CHECK(not gantt->boxes[0].solid);
  CHECK((gantt->boxes[3].shape == DiagramBoxShape::DIAMOND));
  CHECK(gantt->boxes[3].palette == 0);
  CHECK((gantt->boxes[4].solid and gantt->boxes[4].palette == 2));
  CHECK(not gantt->lines.empty());
  CHECK(not gantt->labels.empty());
  CHECK((gantt->labels.front().text == "A Gantt Diagram" and gantt->labels.front().font_scale == 1.15));
  auto milestone_gap = false;
  for (auto const &label : gantt->labels) {
    milestone_gap = milestone_gap or (label.text == "Milestone" and label.position.x == gantt->boxes[3].bounds.x + 3);
  }
  CHECK(milestone_gap);

  // ---- timeline ----
  auto timeline = scene_of("timeline\n  title History\n  section Early\n    2002 : LinkedIn\n    2004 : Facebook : Google\n");
  CHECK(not timeline->boxes.empty());
  CHECK(not timeline->fills.empty());

  // ---- journey ----
  auto journey = scene_of("journey\n  title My day\n  section Go\n    Task: 5: Me\n    Other: 2: You, Me\n");
  CHECK(journey->fills.size() == 7);
  CHECK(not journey->labels.empty());

  // ---- mindmap ----
  auto mindmap = scene_of("mindmap\n  root((mindmap))\n    Origins\n      Long history\n    Research\n");
  CHECK(mindmap->boxes.size() == 4);
  CHECK((mindmap->palette == DiagramPalette::GRAPH));
  CHECK((mindmap->boxes[0].shape == DiagramBoxShape::CIRCLE));
  CHECK((mindmap->boxes[0].palette == 0));
  CHECK((mindmap->boxes[1].shape == DiagramBoxShape::ROUNDED));
  CHECK((mindmap->boxes[1].palette == 1 and mindmap->boxes[2].palette == 1));
  CHECK(mindmap->boxes[3].palette == 2);
  CHECK(mindmap->lines.size() == 3);
  auto connected = true;
  for (auto const &line : mindmap->lines) {
    connected = connected and line.curved and line.palette >= 0 and line.points.size() == 2;
  }
  CHECK(connected);
  auto disjoint = true;
  for (auto i = std::size_t { 0 }; i < mindmap->boxes.size(); ++i) {
    for (auto j = i + 1; j < mindmap->boxes.size(); ++j) {
      auto const a = mindmap->boxes[i].bounds;
      auto const b = mindmap->boxes[j].bounds;
      disjoint = disjoint and (a & b).empty();
    }
  }
  CHECK(disjoint);

  // ---- pie ----
  auto pie = scene_of("pie showData\n  title Key elements\n  \"Dogs\" : 386\n  \"Cats\" : 85\n");
  CHECK((pie->palette == DiagramPalette::GRAPH));
  CHECK(pie->pies.size() == 1);
  auto const &chart = pie->pies[0];
  CHECK(chart.slices.size() == 2);
  CHECK((chart.slices[0].palette == 0 and chart.slices[1].palette == 1));
  CHECK(std::abs(chart.slices[0].fraction - 386.0 / 471.0) < 1e-6);
  CHECK(pie->fills.size() == 2);
  CHECK(not pie->fills[0].overlay);
  CHECK(pie->fills[0].swatch);
  auto legend = false;
  auto percent = false;
  for (auto const &label : pie->labels) {
    legend = legend or label.text == "Dogs [386]";
    percent = percent or label.text == "82%";
  }
  CHECK(legend and percent);

  // ---- quadrant ----
  auto quadrant = scene_of(R"(
quadrantChart
  title Reach
  x-axis Low --> High
  y-axis Low --> High
  quadrant-1 Expand
  quadrant-2 Promote
  quadrant-3 Re-evaluate
  quadrant-4 Improve
  Campaign A: [0.3, 0.6]
  Campaign B: [0.45, 0.23]
)");
  CHECK(quadrant->fills.size() == 2);
  CHECK(not quadrant->labels.empty());

  // ---- xychart ----
  auto xychart = scene_of(R"(
xychart-beta
  title Sales
  x-axis [jan, feb, mar]
  y-axis "Revenue" 0 --> 100
  bar [50, 60, 70]
  line [50, 60, 70]
)");
  CHECK(not xychart->fills.empty());
  CHECK(not xychart->lines.empty());

  // ---- radar ----
  auto radar = scene_of("radar-beta\n  axis a, b, c\n  curve c1{2, 4, 6}\n  curve c2{1, 2, 3}\n");
  CHECK(not radar->fills.empty());
  CHECK(radar->labels.size() >= 4);

  // ---- sankey ----
  auto sankey = scene_of("sankey-beta\nA,B,10\nB,C,5\n");
  CHECK(sankey->boxes.size() == 3);
  CHECK(sankey->lines.size() == 2);

  // ---- treemap ----
  auto treemap = scene_of("treemap-beta\n\"Section 1\"\n    \"Item 1\": 5\n    \"Item 2\": 3\n\"Section 2\"\n    \"Item 3\": 10\n");
  CHECK(not treemap->boxes.empty());
  CHECK(not treemap->labels.empty());

  // ---- kanban ----
  auto kanban = scene_of("kanban\n  Todo\n    [Create docs]\n    docs[Write a blog]\n      assigned: adam\n      ticket: MC-2037\n  Done\n    [Shipped]\n");
  CHECK(kanban->boxes.size() >= 5);

  // ---- packet ----
  auto packet = scene_of("packet-beta\n  title TCP\n  0-15: \"Source Port\"\n  16-31: \"Destination Port\"\n");
  CHECK(packet->boxes.size() == 2);
  CHECK((packet->boxes[0].bounds.right() == packet->boxes[1].bounds.x));
  CHECK((packet->boxes[1].bounds.width == packet->boxes[0].bounds.width));

  // ---- declined input: the block stays a code fence ----
  CHECK(declined("not a diagram at all\njust words\n"));
  CHECK(declined("sequenceDiagram\n"));
  CHECK(declined("flowchart TD\n"));
  CHECK(declined("classDiagram\n"));
  CHECK(declined("pie\n"));
  CHECK(declined(""));
  CHECK(declined("%% only a comment %%\n"));
}
