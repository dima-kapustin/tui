#include <tui++/graph/Graph.h>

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

void test_Graph() {
  std::fprintf(stderr, "test_Graph: model builder\n");
  auto graph = Graph { true };
  CHECK(graph.is_directed());
  auto a = graph.add_node("a", "Node A");
  auto b = graph.add_node("b");
  CHECK(a == 0);
  CHECK(b == 1);
  CHECK(graph.add_node("a", "Renamed") == a);
  CHECK((graph.get_nodes()[a].label == "Renamed"));
  CHECK((graph.get_nodes()[b].label.empty()));
  CHECK(graph.find_node("b") == b);
  CHECK(graph.find_node("missing") == Graph::npos);
  auto e = graph.add_edge(a, b, "edge", 2.5);
  CHECK(e == 0);
  CHECK(graph.add_edge(a, 99) == Graph::npos);
  CHECK((graph.get_edges()[0].weight == 2.5));

  auto undirected = Graph { false };
  CHECK(not undirected.is_directed());
}
