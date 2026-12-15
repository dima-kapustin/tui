#include <tui++/graph/DotLoader.h>

#include <cstdio>
#include <cstdlib>

using namespace tui::graph;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

void test_DotLoader() {
  std::fprintf(stderr, "test_DotLoader: DOT subset\n");
  auto const parsed = parse_dot(R"(
    digraph deps {
      node [shape=box]
      "internal/regexp" [label="regexp", color="#00aaff"]
      bytes [label="bytes"]
      "internal/regexp" -> bytes [label="uses", weight=2.5]
      bytes -> sort -> strconv
      edge [color=red]
      sort -> strconv [label="last"]
    }
  )");
  CHECK(parsed.ok());
  auto const &graph = parsed.graph;
  CHECK(graph.is_directed());
  CHECK(graph.get_nodes().size() == 4);
  auto const regexp = graph.find_node("internal/regexp");
  CHECK(regexp != Graph::npos);
  CHECK((graph.get_nodes()[regexp].label == "regexp"));
  CHECK(graph.get_nodes()[regexp].color.has_value());
  CHECK((graph.get_nodes()[regexp].shape == NodeShape::SQUARE));
  auto const bytes = graph.find_node("bytes");
  CHECK(bytes != Graph::npos);
  CHECK((graph.get_nodes()[bytes].label == "bytes"));
  CHECK(graph.get_edges().size() == 4);
  CHECK((graph.get_edges()[0].label == "uses"));
  CHECK((graph.get_edges()[0].weight == 2.5));
  CHECK((graph.get_edges()[1].label.empty()));
  CHECK(graph.get_edges()[3].color.has_value());
  CHECK((graph.get_edges()[3].label == "last"));

  auto const rounded = parse_dot(R"(
    graph flow {
      node [shape=rounded]
      a [label="Alpha"]
      a -- b -- c
      a -- c [color="#ff0000", label="long\nlabel"]
    }
  )");
  CHECK(rounded.ok());
  CHECK(not rounded.graph.is_directed());
  CHECK(rounded.graph.get_nodes().size() == 3);
  CHECK((rounded.graph.get_nodes()[0].shape == NodeShape::ROUNDED));
  CHECK(rounded.graph.get_edges().size() == 3);
  CHECK(rounded.graph.get_edges()[2].color.has_value());

  auto const multiline = parse_dot(R"(
    digraph g { a [label="line1\nline2"]; a -> b [label="x\ny"]; }
  )");
  CHECK(multiline.ok());
  CHECK((multiline.graph.get_nodes()[0].label == "line1\nline2"));
  CHECK((multiline.graph.get_edges()[0].label == "x y"));

  CHECK(not parse_dot("").ok());
  CHECK(not parse_dot("not a graph {}").ok());
  CHECK(not parse_dot("digraph g { a -> b ").ok());
  CHECK(not parse_dot("digraph g { a [label=\"unterminated] }").ok());
}
