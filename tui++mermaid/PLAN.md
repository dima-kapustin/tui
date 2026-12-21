# tui++mermaid - plan

`tui++mermaid` is an extension project of the tui tree: a standalone CMake
project the root super-build also adds (`TUI_ENABLE_MERMAID`). It depends on
`tui++` and `tui++graph`. The core library never includes a `tui++/mermaid/`
header.

The project is the mermaid block plugin for `MarkdownView`: a fenced code block
whose info word is `mermaid` is claimed through the generic
`markdown::BlockPlugin` API and rendered as a diagram instead of code. A block
the parser declines stays a highlighted code fence.

## Layout

```
tui++mermaid/
  CMakeLists.txt
  PLAN.md
  Inc/tui++/mermaid/
    MermaidPlugin.h     create_mermaid_plugin(): the markdown::BlockPlugin for mermaid fences
    DiagramScene.h      the scene model in text cells: boxes, lines, fills, labels, pies
    DiagramView.h       the component that displays one DiagramScene
  Src/
    MermaidPlugin.cpp   the plugin: fence detection, BlockContent wrappers for GraphView/DiagramView
    Dispatch.cpp        parse_mermaid: the first keyword selects the diagram family
    Common.cpp          preprocess (frontmatter, comments, directives, title) and shared helpers
    Flow.cpp            flowchart / graph: shapes, connectors, subgraphs, styles
    GraphFamily.cpp     class, state, ER, requirement, C4, gitGraph, block-beta, architecture-beta
    Sequence.cpp        sequenceDiagram and the basic ZenUML adapter
    Time.cpp            gantt, timeline, journey
    Tree.cpp            mindmap
    Charts.cpp          pie, quadrantChart, xychart-beta, radar-beta, sankey-beta,
                        treemap-beta, kanban, packet-beta
    DiagramView.cpp     the component and its backend-neutral delegate
  tests/
    CMakeLists.txt
    Src/main.cpp, test_MermaidParse.cpp, test_MermaidView.cpp, test_MermaidTheme.cpp
```

## Rendering and layout

- The plugin returns two kinds of `markdown::BlockContent`. Graph-family
  diagrams (flowchart, class, state, ER, requirement, C4, gitGraph, block,
  architecture) build a `tui::graph::Graph`, lay it out with `LayeredLayout`
  and show the `GraphScene` through the core `GraphView`. The remaining
  families lay out a `DiagramScene` and show it through `DiagramView`.
- `DiagramView`'s delegate paints the scene's cell coordinates through
  `Graphics`, scaled by the text metrics (1x1 on text, the cell size in pixels
  on sixel), so one paint path serves both backends: boxes (rect, rounded,
  diamond, circle, hexagon, cylinder, parallelogram, stadium, note, frame,
  activation), connectors with end markers and line styles, filled bars/rasters,
  pie discs (70%-tinted palette wedges, a border ring and radial separators),
  chamfered frame-title tabs, curved and slanted connectors, and labels. Pixel
  mode uses the anti-aliased `Graphics` primitives: `fill_ellipse` /
  `draw_ellipse` for circles and pie rings, `fill_polygon` / `draw_polyline`
  for diamonds, hexagons, parallelograms, wedges, frame tabs, curves and
  slanted connectors, and `fill_triangle` for arrowheads. Pie discs and
  pixel circle boxes scale their vertical radius by the screen's unit aspect
  (`Screen::get_unit_aspect_ratio`), as the sixel glyph font does, so a
  terminal that stretches its sixel cell keeps them round and text
  proportioned.
- `MarkdownView` measures a plugin block in backend units (cells times the cell
  metrics) and hosts `create_view()` as a windowed child like a table; copy of a
  selection covering a plugin block writes the fence's source.

## Supported diagram families

- `flowchart` / `graph`: node shapes (`[]`, `()`, `([])`, `[[]]`, `[()]`,
  `((()))`, `(())`, `>]`, `{}`, `{{}}`, `[/ /]`, `[\ \]` trapezoids and
  parallelograms), connectors (`-->`, `---`, `-.->`, `==>`, `~~~`, `<-->`,
  `--o`, `--x`, inline `-- text -->` and pipe `-->|text|` labels, chains, `&`
  groups), nested `subgraph` clusters, `classDef` / `class` / `style` /
  `linkStyle`, `%%` comments, `%%{init}%%` directives, frontmatter, directions
  TD/TB/LR/RL/BT. The layered layout follows Mermaid's dagre pipeline: label
  dummies, clusters owning their touching dummy chains in contiguous ordering
  blocks, Brandes-Kopf compaction and cluster bounds enclosing members and
  cluster-owned dummies (edge bends and label pills) with a centred title.
  Connectors follow a D3 `curveBasis` spline through their route waypoints
  (`curved_edges`; two-point routes stay straight) with arrowheads at the node
  outline, approximated on the cell grid with rounded corner glyphs. Circle
  nodes are two cells wide per row so the pixel outline stays round, with
  the sixel radius compensating the screen's unit aspect.
- `classDiagram`: classes with members and `<<annotations>>`, namespaces,
  relationship connectors (`<|--`, `--|>`, `*--`, `o--`, `-->`, `..>`, ...)
  with labels; `classDef` / `cssClass` / `style`.
- `stateDiagram` / `stateDiagram-v2`: `state` descriptions and `as` aliases,
  composite states as clusters, `[*]` pseudo states, transitions with labels,
  choice/fork/join shapes, `direction`.
- `erDiagram`: entity attribute blocks, cardinality connectors (`||--o{`,
  `}|..|{`, ...) with labels.
- `requirementDiagram`: requirement/element blocks and `- satisfies ->`
  style relations.
- C4: Person/System/Container/Component elements, boundaries and nodes as
  clusters, `Rel`/`BiRel`/`Rel_*` edges. Side hints and icons are ignored.
- `gitGraph`: commits (id/tag/msg/type), branches, checkout/switch, merge,
  cherry-pick, mainBranch.
- `block-beta`: blocks (`id["label"]`), nested `block:id` groups, flowchart
  connectors. Grid columns are ignored (the layered layout places blocks).
- `architecture-beta`: groups as clusters, services and junctions, `in` group
  membership, `a:T -- B:b` edges (side letters are ignored).
- `sequenceDiagram`: participants/actors with aliases, `autonumber`, message
  arrows (`->>`, `-->>`, `->`, `-->`, `-x`, `--)` and variants), `+`/`-`
  activations, `activate`/`deactivate`, notes (over/left/right), frames
  (`loop`, `alt`/`else`, `opt`, `par`/`and`, `critical`/`option`, `break`,
  `rect rgb(...)`, `box`), self messages, `destroy`. Activation bars are
  bordered; on the pixel backend their top and bottom edges meet the first and
  last message lines, incoming arrows end on the bar edge and outgoing lines
  start there. Frame kinds draw on a chamfered tab in the frame's top-left
  corner. `zenuml` is accepted as a basic message adapter.
- `gantt`: dateFormat/axisFormat, sections, tasks with id/tags/dates/durations
  and `after` dependencies, milestones, done/active/crit tags.
- `timeline`, `journey`, `mindmap` (radial layout around a circled root:
  rounded boxes on rings, sequential branch palettes and curved connectors),
  `pie` (title, percentage labels inside the slices, legend with
  `Name [value]` under `showData`), `quadrantChart`, `xychart-beta`,
  `radar-beta`, `sankey-beta`, `treemap-beta`, `kanban`, `packet-beta`.

## Theme

- `DiagramView` reads `DiagramView.Box.BorderColor`, `DiagramView.Line.Color`,
  `DiagramView.Grid.Color`, `DiagramView.Axis.Color`,
  `DiagramView.Pie.BorderColor`, `DiagramView.Frame.BorderColor`,
  `DiagramView.Frame.TitleBackgroundColor`,
  `DiagramView.Lifeline.Color`, `DiagramView.Note.BorderColor`,
  `DiagramView.Note.BackgroundColor`, `DiagramView.Activation.BackgroundColor`,
  `DiagramView.Activation.BorderColor`, `DiagramView.Bar.Color`,
  `DiagramView.Bar.SecondaryColor` and
  `DiagramView.PaletteColor1..8`. The palette colors outlines, labels and chart
  fills; a palette box takes its border color with a 15% tinted fill over the
  document face, and solid boxes fill with the palette color itself (gantt
  active and critical bars). Pie and mindmap scenes (`DiagramPalette::GRAPH`)
  resolve their palette through the categorical `GraphView.PaletteColor1..8`;
  pie slices take a 70% tint over the face, the ring and separators take
  `DiagramView.Pie.BorderColor`, and legend chips are inset solid squares;
  mindmap colours the root and each top-level branch sequentially for box
  borders, 15%-tinted fills and connectors. The keys have
  built-in defaults in `TextTheme::init_component_defaults`, blocks in all four
  `.tui/laf/{text,sixel}/{light,dark}.tui` files and checks in
  `test_MermaidTheme`.
  The component has no face keys of its own: `MarkdownView` syncs the
  document's face onto the child, so an unstyled diagram blends into the
  document.
- Text sizes in a scene are relative to the document font (`font_scale` on
  boxes and labels), resolved against the face in `DiagramView`, so the gantt
  title, bar labels and axis dates keep their proportions and fit their cells
  at any sixel cell size.
- Because `MarkdownView` scopes its theme (`Theme.Scope = "MarkdownView"`), a
  stylesheet can nest `DiagramView { ... }` under `MarkdownView { ... }` to
  style the diagrams of that view only; graph-family diagrams resolve the
  core `GraphView.*` block instead: node palettes from
  `GraphView.PaletteColor1..8` (border plus a 15% tinted fill), edges from
  `GraphView.Edge.Color` unless a `linkStyle` names a stroke, and subgraphs
  from `GraphView.Cluster.BackgroundColor`, `.BorderColor` and
  `.ForegroundColor`.

## Tests and verification

- `tui++mermaid-tests` covers every diagram family's parse and scene through
  `parse_mermaid` (`test_MermaidParse`), plugin children, copy source, fallback
  and scoped theme lookup in a `MarkdownView` on the text screen
  (`test_MermaidView`), and the `DiagramView.*` keys and palette across the
  example themes (`test_MermaidTheme`).
- `tui++tests/Src/test_MarkdownPlugin.cpp` covers the generic block-plugin API
  with a fake plugin (sizing, child windowing on scroll, copy, cache
  invalidation on a stream re-parse, decline and removal).
- `tui++tests/Src/test_SixelGraphics.cpp` covers the anti-aliased `Graphics`
  primitives used by the sixel delegate on an off-screen `SixelScreen`.
- `./build.sh` builds and runs the packs. Visual checks run
  `tui++demo --page markdown` on `text` and `sixel`.
