// tui++mermaid-tests: the plugin's automated regression pack.
#include <cstdio>

void test_MermaidParse();
void test_MermaidView();
void test_MermaidTheme();

int main() {
  test_MermaidParse();
  test_MermaidView();
  test_MermaidTheme();
  std::fprintf(stderr, "tui++mermaid-tests: all suites passed\n");
  return 0;
}
