// tui++graph-tests: the extension's automated regression pack.
#include <cstdio>

void test_Graph();
void test_DotLoader();
void test_EdgeRouter();
void test_LayeredLayout();

int main() {
  test_Graph();
  test_DotLoader();
  test_EdgeRouter();
  test_LayeredLayout();
  std::fprintf(stderr, "tui++graph-tests: all suites passed\n");
  return 0;
}
