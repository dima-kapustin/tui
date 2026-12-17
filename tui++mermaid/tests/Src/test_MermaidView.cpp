// Exercises the plugin inside a MarkdownView: a fence claimed by the plugin
// becomes a child view (GraphView for the graph family, DiagramView for the
// scene family), a fence the plugin declines stays a code block, copy keeps
// the fence source, and a theme nested under MarkdownView reaches the
// diagram child through the scoped lookup.
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/MarkdownView.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/graph/GraphView.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <tui++/mermaid/DiagramView.h>
#include <tui++/mermaid/MermaidPlugin.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

void test_MermaidView() {
  std::fprintf(stderr, "test_MermaidView: plugin children, copy and theme scope\n");
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto view = make_component<MarkdownView>();
  pane->set_viewport_view(view);
  frame->set_visible(true);
  auto settle = [&] {
    frame->validate();
    while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    }
    frame->validate();
  };
  // Paints the frame onto the text screen and returns what was emitted.
  auto paint = [&] {
    auto capture = std::ostringstream { };
    auto *old_cout = std::cout.rdbuf(capture.rdbuf());
    dynamic_cast<TextScreen &>(screen).clear();
    screen.refresh();
    std::cout.rdbuf(old_cout);
    return capture.str();
  };

  // Without the plugin the mermaid fence is an ordinary highlighted code block
  // and the view has no children.
  view->set_markdown("```mermaid\nflowchart TD\n  A[Start] --> B[End]\n```\n");
  settle();
  CHECK(view->get_block_count() == 1);
  CHECK(view->get_component_count() == 0);
  auto const code_height = view->get_preferred_size().height;
  CHECK(code_height > 0);

  auto plugin = mermaid::create_mermaid_plugin();
  CHECK(plugin != nullptr);
  view->add_block_plugin(plugin);
  settle();
  CHECK(view->get_block_count() == 1);
  CHECK(view->get_component_count() == 1);
  auto graph_child = std::dynamic_pointer_cast<GraphView>(view->get_component(0));
  CHECK(graph_child != nullptr);
  CHECK(graph_child->get_scene() != nullptr);
  CHECK(graph_child->get_scene()->nodes.size() == 2);
  CHECK((graph_child->get_scene()->nodes[0].label == "Start"));
  CHECK(graph_child->get_scene()->edges.size() == 1);
  CHECK((graph_child->get_scene()->nodes[0].palette == 0));
  CHECK(not graph_child->get_scene()->nodes[0].border_color.has_value());
  // The graph child paints its node labels through the GraphView delegate.
  CHECK(paint().find("Start") != std::string::npos);

  // Selecting the document copies the fence's source, diagram block included.
  view->select_all();
  view->copy();
  auto const copied = Clipboard::get_text();
  CHECK(copied.find("flowchart TD") != std::string::npos);
  CHECK(copied.find("A[Start] --> B[End]") != std::string::npos);

  // A sequence diagram yields the plugin's own DiagramView child.
  view->set_markdown("```mermaid\nsequenceDiagram\n  Alice->>Bob: hello\n```\n");
  settle();
  CHECK(view->get_component_count() == 1);
  auto diagram_child = std::dynamic_pointer_cast<mermaid::DiagramView>(view->get_component(0));
  CHECK(diagram_child != nullptr);
  CHECK(diagram_child->get_scene() != nullptr);
  CHECK(not diagram_child->get_scene()->lines.empty());
  CHECK(not diagram_child->get_scene()->boxes.empty());
  // The diagram child paints its participant and message text through
  // DiagramViewUI on the same text screen.
  CHECK(paint().find("Alice") != std::string::npos);
  CHECK(paint().find("hello") != std::string::npos);

  // The diagram child resolves the flat DiagramView theme block by default.
  auto const flat_border = laf::LookAndFeel::get<std::optional<Color>>(diagram_child.get(), "DiagramView.Box.BorderColor");
  CHECK(flat_border.has_value());

  // One stylesheet for the markdown view: nesting DiagramView under
  // MarkdownView overrides the block for the diagrams of that view only.
  auto laf = screen.get_look_and_feel();
  auto preview = laf->make_theme_text("MarkdownView {\n    DiagramView {\n        Box {\n            BorderColor: #123456\n        }\n    }\n}\n");
  CHECK(preview != nullptr);
  {
    auto scope = laf::LookAndFeel::ThemeScope { preview };
    auto const scoped = laf::LookAndFeel::get<std::optional<Color>>(diagram_child.get(), "DiagramView.Box.BorderColor");
    CHECK((scoped == Color { 0x12, 0x34, 0x56 }));
    // Keys the stylesheet does not nest keep the flat lookup.
    auto const line_color = laf::LookAndFeel::get<std::optional<Color>>(diagram_child.get(), "DiagramView.Line.Color");
    CHECK(line_color.has_value());
    CHECK((line_color != Color { 0x12, 0x34, 0x56 }));
  }
  // A document without mermaid blocks has no diagram children and is styled
  // the same either way.
  view->set_markdown("# Plain\n\nA paragraph.\n");
  settle();
  CHECK(view->get_component_count() == 0);

  // A fence the plugin declines (no participants) stays a code block.
  view->set_markdown("```mermaid\nsequenceDiagram\n```\n");
  settle();
  CHECK(view->get_component_count() == 0);

  // Removing the plugin turns the diagram back into a code block.
  view->set_markdown("```mermaid\nflowchart LR\n  A --> B\n```\n");
  settle();
  CHECK(view->get_component_count() == 1);
  view->remove_block_plugin(plugin.get());
  settle();
  CHECK(view->get_component_count() == 0);

  // The info word is matched case-insensitively.
  view->add_block_plugin(plugin);
  view->set_markdown("```Mermaid\nflowchart LR\n  A --> B\n```\n");
  settle();
  CHECK(view->get_component_count() == 1);
}
