# tui++graph - plan

`tui++graph` is an extension project of the tui tree: a standalone CMake
project the root super-build also adds (`TUI_ENABLE_GRAPH`). It depends on
`tui++`; the core library never includes a `tui++/graph/` header.

The graph viewer component itself (`GraphScene`, `GraphView`, `GraphViewUI`,
`SixelGraphViewUI`) lives in core `tui++`, like `SignalWave`, so the
look-and-feel delegates, theme defaults and theme files follow the toolkit's
component rules. This project owns the graph model, layered layout, orthogonal
edge routing, DOT loader, colouring, regression pack and viewer app.

## Layout

```
tui++graph/
  CMakeLists.txt
  PLAN.md
  Inc/tui++/graph/
    Graph.h          directed/undirected graph, nodes, edges, shape/colour/marker/line attributes, clusters
    GraphLayout.h    LayoutOptions, FlowDirection, EdgeColorMode, default palette
    GraphPlacement.h placement-only result: node boxes, cluster bounds, canvas size, node ranks
    LayeredLayout.h  Sugiyama-shaped layout producing GraphPlacement and GraphScene
    WindowedLayout.h viewport-sized Scene and node/edge index mappings
    WindowedGraphView.h scrollable viewport component with its scroll bars
    WindowedGraphViewUI.h wheel/key interactions of the windowed view
    GraphBuilder.h   IndexedGraphBuilder mapping sparse source indices to Graph
    EdgeRouter.h     orthogonal A* grid router with node boxes blocked
    DotLoader.h      Graphviz DOT subset parser
  Src/
    Graph.cpp
    GraphBuilder.cpp
    DagreLayout.h, DagreLayout.cpp
    LayeredLayout.cpp
    LayeredLayoutDetail.h, LayeredLayoutDetail.cpp
    WindowedLayout.cpp
    WindowedGraphView.cpp
    WindowedGraphViewUI.cpp
    EdgeRouter.cpp
    DotLoader.cpp
  tests/
    CMakeLists.txt
    Src/main.cpp, test_Graph.cpp, test_DotLoader.cpp, test_EdgeRouter.cpp,
    test_LayeredLayout.cpp, test_Placement.cpp, test_WindowedLayout.cpp,
    test_WindowedGraphView.cpp
  apps/tui++graph/
    CMakeLists.txt   target tui++graph-app (binary tui++graph)
    src/main.cpp, src/GraphApp.h, src/GraphApp.cpp
```

## Rendering and layout

- The scene is in **grid units** (one unit is one text cell). Node boxes hold
  the full label and a `label_max_width` cap; edge routes are cell polylines
  produced from the layout's continuous route (straight for two-point routes,
  a D3 `curveBasis` spline through the intermediate waypoints when the edges
  are curved) with an optional label pill anchored on a route cell.
- The text delegate merges all routes into one direction-mask grid, so shared
  cells resolve to the right box-drawing junction (`┼`, `├`, ...); non-axis or
  curved routes are sampled and walked as a cell chain with optional rounded
  corner glyphs. The sixel delegate maps the same routes through the screen's
  cell metrics, snapping endpoints to the node shape outline, sampling the
  Basis spline in pixels, and drawing boxes, lines, arrowheads and scaled glyph
  labels through `Graphics` primitives (`draw_polyline`, `draw_ellipse`,
  `fill_triangle`, `fill_ellipse`, `fill_polygon`) whose pixel backend
  anti-aliases via the coverage rasterizer.
- Shortened node and edge labels reserve one cell for `»`
  (`GraphView.EllipsisColor`). Hovering a shortened item expands the full label
  in place as an overlay (`GraphView.Hover.BackgroundColor` / `BorderColor`),
  keeping the scene and layout unchanged. Hover state lives in `GraphView`
  (`MouseMoveEvent` / `MouseOverEvent`), not in `ToolTipManager`. Keyboard
  traversal uses the same hover colours for the chosen outgoing edge, and
  reports selection/pending-edge changes through `ChangeEvent`.
- Path and subgraph highlighting is `GraphView`-owned scene-index state
  (`GraphHighlight`), normalized on `set_highlight` and cleared by `set_scene`;
  a caller showing a window maps its graph indices through
  `WindowedScene::node_indices` / `edge_indices`. The `GraphView.Highlight.*`
  theme block configures the node border stroke/colors, edge stroke/colors,
  border stroke/colors, edge stroke/colors,
  and optional dimming of unhighlighted elements; the built-in look is a
  double node border and heavy edges. Text merges the stroke into the edge
  glyph grid, keeping light arc corners where Unicode has no heavy or double
  arcs; sixel strokes anti-aliased polylines/ellipses/polygons and an inner
  ring for double rounded borders.
- `WindowedGraphView` wraps `GraphView` in a viewport-sized window with its
  vertical and horizontal scroll bars: wheel and Alt+Arrow/Page panning, center
  operations, and graph-index highlights mapped to the current scene on every
  rebuild. Its `WindowedGraphViewUI` delegate owns the wheel listener and the
  window key forwarder, including graph-wide traversal; the component keeps the
  graph, placement, origin, scroll bars and their model wiring. The scroll bars
  appear only when the placement exceeds the viewport.
  Origins, viewport sizes and scrollbar ranges/unit steps stay in grid cells;
  child bounds convert to screen units through the cell metrics. Changing
  options re-places the graph while keeping the nearest visible node anchored
  at its viewport position. Replacing the graph keeps the current options (or
  takes new ones) and re-anchors the nearest visible node by its id. Selection
  changes in the owned GraphView are forwarded as `ChangeEvent`;
  `get_selected_targets()` maps the scene selection back to graph node/edge
  indices, and `has_view_focus()` reports whether the owned view owns focus.
  Plain arrows select nodes spatially across the placement,
  `Ctrl+Right`/`Ctrl+Down`/`Ctrl+Up` choose and follow outgoing edges, and
  `Ctrl+Left` cancels the chosen edge; following an offscreen target pans it
  into view and selects it. `get_pending_edge()` returns the chosen edge as a
  graph edge index. `IndexedGraphBuilder` builds a `Graph` from sparse caller
  indices and keeps both directions of the source-to-graph mapping.
- `LayeredLayout` wraps the dagre pipeline in `DagreLayout`: label-driven node
  sizing (circles are two cells wide per row so the pixel outline stays round,
  diamonds about half their width in rows), DFS back-edge reversal, directed
  longest-path ranks with doubled minimum edge lengths for label ranks
  tightened by edge weight, edge-label dummies at the middle rank, dummy chains
  for every rank span, barycenter crossing reduction that keeps clusters and
  the chains touching them as contiguous blocks with best-layering retention,
  Brandes-Kopf horizontal compaction, rank-height Y placement, cluster bounds
  from placed members and their owned dummies (so edge bends and label pills
  sit inside the border, with non-member nodes on its ranks pushed outside),
  and routes through the dummy chain clipped to the node shape; self-loops keep
  their own route. `LayeredLayout::place` returns the placement without the
  routes; `WindowedLayout` slices that placement into a viewport-sized scene
  with `EdgeRouter`/port allocation for nearby edges and clipped elbow routes
  for long ones.
- Node shapes are `NodeShape` (the core `GraphNodeShape` the scene carries):
  square, rounded, diamond, circle, hexagon, cylinder, parallelogram and
  stadium, per node or the layout default (`rounded_nodes`). The text delegate
  spell them with slanted or rounded corner glyphs; the sixel delegate
  rasterises the true outlines through `Graphics` (anti-aliased ellipses,
  polygons, polylines and rounded rectangles). Circular outlines (circle
  nodes, cylinder caps, stadium arcs and circle edge heads) divide their
  vertical radius by the screen's unit aspect so a terminal that stretches
  its sixel cell keeps them round, matching the raster font's glyph
  compensation. Edge ends carry a
  `GraphEdgeHead` (none, arrow, circle, cross) and the route a `GraphEdgeLine`
  (solid, dashed, dotted, thick, invisible); unset model values take the layout
  defaults (directed graphs put an arrow at the target). Text paints dashed
  runs with dash glyphs, sixel draws dash segments along arc length.
  `curved_edges` marks a scene's edges `curved`: routes with three or more
  points become a D3 `curveBasis` spline (uniform cubic B-spline with linear
  end segments), while two-point routes stay straight; the text delegate
  approximates the sampled route with rounded corner glyphs, and sixel draws
  the sampled cubic segments and anti-aliased arrowheads at the node outline.
- A `Cluster` groups nodes under a label. The layout nests a cluster whose
  nodes are a strict subset of another's, assigns dummy chains touching a
  cluster to its ordering block so members stay contiguous, encloses the
  placed member boxes and cluster-owned dummy boxes (edge bends and label
  pills) with padding, and pushes non-member nodes on its ranks outside its
  boundary; `GraphScene` carries the cluster boxes with a centred label and
  both delegates paint the border and label.

## App

```
tui++graph [text|sixel] [--theme FILE] [--log-events]
           [--flow down|right] [--color source|target|none]
           [--node-label-width N] [--edge-label-width N]
           [--rounded] [--rounded-nodes] [--rounded-edges] [FILE]
```

With no file the app draws a built-in package-dependency graph; `-` reads DOT
from stdin. The Graph menu configures node/edge label width caps separately,
node shape, edge corners, flow direction, edge colour mode and highlighting
(sample path, node border stroke, edge line stroke, dim others); the status
bar shows counts and the current label settings. Theme palette keys
`GraphView.PaletteColor1..8` colour nodes and (in source/target mode) edges;
`GraphView.Cluster.BackgroundColor`, `.BorderColor` and `.ForegroundColor`
style subgraph boundaries; `GraphView.Highlight.*` keys style the highlighted
path.

## Tests and verification

- `tui++tests/Src/test_GraphView.cpp` covers elision, rounded boxes, corner
  glyphs, arrows, label pills, the hover overlay and hit testing on the text
  screen; `test_GraphViewHighlight` covers highlight state, double node
  borders, heavy edges, shared junctions, rounded strokes, colours, dimming and
  style overrides; `test_SixelGraphics.cpp` covers the anti-aliased `Graphics`
  primitives (strokes, ellipses, triangles, polygon fills, rounded rectangles,
  clipping and translation) on an off-screen `SixelScreen`. `test_Theme` checks
  the `GraphView.*` and `GraphView.Highlight.*` keys in every theme file.
- `tui++graph-tests` covers the model, DOT parser, router, layout, shapes,
  edge markers/line styles, nested clusters and edge labels kept inside
  cluster-owned bounds.
- `./build.sh` builds and runs both packs. Visual checks run the app on `text`
  and `sixel`; the sixel stream is checked with the terminal or a probe
  sampling `SixelScreen::debug_pixels()`.
