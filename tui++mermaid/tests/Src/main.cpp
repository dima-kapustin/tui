// tui++mermaid-tests: the plugin's automated regression pack.
//
// Run the pack by hand with stdout redirected (`> /dev/null`): the text screen
// takes its geometry from the console on stdout, while the paint suites assume
// the 80x24 fallback a non-console stdout selects. stderr keeps the suite log
// visible; the build's regression targets capture stdout already.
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
