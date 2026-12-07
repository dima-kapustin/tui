---
name: plan
description: Plan a change at maximum effort - research the code through the knowledge graph and the source, weigh the forks, and present boundaries, steps, verification and risks for approval, without editing a file. Load for "plan this", "think it through", "how should we do this", or before starting any change whose shape is not obvious.
---

# Plan before building

The task is the one the user asked for in the turn that loaded this skill.

The plan is the deliverable: research runs deep here, and the code is written in a separate turn once the
user approves it. That is why this skill writes nothing.

## 1. No edits

No `edit_file`, `write_file`, `apply_refactor_tool`, and no terminal command that changes the tree, the build
output or the repository state. Research is the graph, reads, greps and read-only commands (`git log`,
`git diff`, `git status`).

End the turn with the plan and a question about it. Implementation starts only after the user approves.

## 2. Research - the graph first

Use the graph tools in the order below; that is what a plan needs from them.

1. `get_minimal_context_tool` with the task - the entry point of every graph query.
2. `semantic_search_nodes_tool` / `query_graph_tool` - the entry points, and every caller of them.
3. `get_impact_radius_tool` - what the change reaches.
4. `get_affected_flows_tool` - the execution flows that pass through the affected code.
5. `query_graph_tool` with `tests_for` - whether coverage exists, and where it lives.

`codegraph_explore` returns the source of the matching symbols with the call path among them in one read -
use it when the plan needs the code, not only the edges. `grep` / `find_path` / `read_file` for what the
graph does not index: CMake, `cmake/TuiCommon.cmake`, `build.sh`, JSON, scripts, docs.

The order is not a preference. A symbol search alone misses what the callers and flows show, and an impact
radius computed from a guessed symbol is wrong.

## 3. What the plan contains

- **Boundaries.** Which project or projects the change touches: the `tui++` library (`tui++/Inc`,
  `tui++/Src`), the test executable (`tui++tests`), or one of the demos and probes (`tui++MenuBarDemo`,
  `tui++WidgetDemo`, `tui++SymbolTest`, `tui++ScrollPaneDemo`, `tui++TextAreaDemo`, `tui++ButtonDemo`,
  `tui++SixelFontDemo`, `tui++PerfProbe`). Name whether it crosses
  a boundary: the public `tui++` API into the demo and test executables, the text backend against the sixel
  backend behind `Screen`/`Graphics`, the widget layer against the terminal I/O in
  `tui++/Src/terminal/`, or the toolkit's drawn text against `Messages` translation bundles.
- **Forks.** Where a decision has more than one real answer, name the alternatives, choose one and say why.
  A list of options without a recommendation is not a plan. When the fork is about where painting,
  behaviour or state lives, name the Swing counterpart the tree follows - `Component`/`ComponentUI`, a
  `*Model` firing `ChangeEvent`, `Viewport` as `JViewport`, `ScrollPane`/`ScrollBar`, `LookAndFeel`/
  `Theme` - and recommend extending that mechanism over a new one (`authoring-concise-code` rule 16).
- **Steps.** Numbered, each with the files and functions it changes (`file.cpp:42`), in the order that is
  safe to apply.
- **Verification.** What proves the result, by the rules in `building-and-testing`: the super-build
  (`./build.sh`) and the `tui++tests` regression pack, or a standalone project build when the change is
  confined to one demo. A change in the emission path is measured with `tui++PerfProbe` (see
  `measuring-render-performance`). A visual change is checked by running the relevant demo on both the text
  and sixel backends (see `running-demos`): name the window and the interaction, and say which step needs a
  person at the terminal. If there is nothing to verify with, say so plainly.
- **Risks.** What breaks at the call sites, what has to be migrated, where no test covers the change. Add
  the traps the project's skills record when they apply: a public header change reaches every demo and the
  tests, a terminal-restore path is exercised only on abnormal exit (`running-demos`), a repaint change can
  look correct on text and wrong on sixel, and a translation key is the widget's own text (`authoring-translations`).

## 4. Approval

End the turn with the plan and a direct question - is it approved, or which fork should change? The same
turn does not go on to edit.

## What not to do

- Do not retell code that the diff or the graph already shows.
- Do not inflate the plan into a design document: it has to be enough to start writing code from, not to
  read like a specification.
- Do not wrap a one-edit, one-file change in a plan: say it is one step and ask to make it.
