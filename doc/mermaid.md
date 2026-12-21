# Mermaid diagrams in MarkdownView

`tui++mermaid` is an extension plugin for `MarkdownView` (see
`tui++mermaid/PLAN.md`): a fenced code block whose info word is `mermaid` is
claimed through the generic `markdown::BlockPlugin` API and painted as a
diagram instead of a code block. A block the parser declines stays a syntax
highlighted code fence.

Register the plugin once on a `MarkdownView`:

```cpp
#include <tui++/mermaid/MermaidPlugin.h>

view->add_block_plugin(mermaid::create_mermaid_plugin());
```

The demo registers it on its Markdown page; open this file there with
`File > Open` on either backend to see the diagrams below:

```sh
build/tui++demo/tui++demo.exe [text|sixel] --page markdown
```

## Examples

```mermaid
flowchart TD
  A[Start] --> B{Is it?}
  B -->|yes| C[Run]
  B -->|no| D[Stop]
  subgraph loop[Retry loop]
    C -.-> E((Again))
    E --> B
  end
```

```mermaid
sequenceDiagram
  participant A as Alice
  participant B as Bob
  A->>+B: Hello Bob
  B-->>-A: Hi Alice
  Note over A,B: a note
  alt is well
    A->>B: good
  else is sick
    A->>B: not good
  end
```

```mermaid
gantt
  title A release plan
  dateFormat YYYY-MM-DD
  section Build
    Core           :a1, 2024-01-01, 10d
    Plugins        :after a1, 8d
  section Ship
    Milestone      : milestone, 2024-01-20, 0d
    Review         : crit, active, 2024-01-20, 5d
```

```mermaid
pie showData
  title Diagram families
  "Graph" : 8
  "Sequence" : 4
  "Charts" : 7
```

```mermaid
mindmap
  root((mermaid))
    Graph family
      flowchart
      classDiagram
    Scene family
      sequenceDiagram
      gantt
      pie
```

## Diagram families

Graph-family diagrams (flowchart/graph, class, state, ER, requirement, C4,
gitGraph, block-beta, architecture-beta) build a `tui::graph::Graph`, lay it
out with `LayeredLayout` and paint it through `GraphView`. The scene families
(sequenceDiagram, gantt, timeline, journey, mindmap, pie, quadrantChart,
xychart-beta, radar-beta, sankey-beta, treemap-beta, kanban, packet-beta) lay
out a `DiagramScene` and paint it through `DiagramView`. ZenUML is accepted as
a basic message adapter. Flowchart and graph connectors follow a D3 `curveBasis`
spline through the layout's dummy and label waypoints (straight for two-point
routes), with arrowheads meeting the node shape outline and the text backend
approximating the same route on the cell grid. Mindmap lays its tree out
radially around a circled root, with rounded boxes coloured per top-level
branch and curved connectors; sequence activation bars carry a border whose
top and bottom edges meet the first and last message lines, and sequence
frames sit under a chamfered title tab in the frame's top-left corner.

Both views paint through `Graphics` scaled by the text metrics (cells on the
text backend, pixels on sixel), so one delegate path serves both backends.
On sixel the primitives anti-alias: lines, curves, ellipses, polygon fills,
triangles and rounded rectangles go through the coverage rasterizer, and
subgraph bounds include the edge-label pills they own so a label sits inside
the border rather than on it. Circular geometry (pie discs, circle boxes,
node circles, cylinder caps, stadium arcs and circle edge heads) scales its
vertical radius by the screen's unit aspect (`Screen::get_unit_aspect_ratio`),
and the sixel raster font compresses its glyph ink by the same value, so a
terminal that stretches its sixel cell to the physical font cell keeps discs
round and text proportioned. Text keeps its cell-grid approximations.

## Theme

`DiagramView` reads the accent keys `DiagramView.Box.BorderColor`,
`DiagramView.Line.Color`, `DiagramView.Grid.Color`, `DiagramView.Axis.Color`,
`DiagramView.Pie.BorderColor`, `DiagramView.Frame.BorderColor`,
`DiagramView.Frame.TitleBackgroundColor`, `DiagramView.Lifeline.Color`,
`DiagramView.Note.BorderColor`, `DiagramView.Note.BackgroundColor`,
`DiagramView.Activation.BackgroundColor`, `DiagramView.Activation.BorderColor`,
`DiagramView.Bar.Color`,
`DiagramView.Bar.SecondaryColor` and `DiagramView.PaletteColor1..8` (the
palette for participants, gantt sections, bars and chart fills; palette boxes
take the palette border with a 15% tinted fill over the document face). Pie
and mindmap scenes resolve their palette through the categorical
`GraphView.PaletteColor1..8` instead: pie slices are the palette color with a
70% tint over the document face, the disc ring and slice separators take
`DiagramView.Pie.BorderColor`, and legend chips are solid palette squares;
mindmap colours the root and each top-level branch sequentially from the
first palette color for its box borders, 15%-tinted fills and curved
connectors. It has no face keys of its own: `MarkdownView` syncs the document
face onto the child, so an unstyled diagram blends into the document.

Because `MarkdownView` scopes its theme under `MarkdownView`, one stylesheet
can style the diagrams of one view only; graph-family diagrams resolve the
core `GraphView.*` block instead, with node colors from
`GraphView.PaletteColor1..8` (border plus a 15% tinted fill) and subgraph
boundaries from `GraphView.Cluster.BackgroundColor`, `.BorderColor` and
`.ForegroundColor`:

```
MarkdownView {
    DiagramView {
        Box {
            BorderColor: #123456
        }
    }
}
```
