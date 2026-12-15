// tui++graph-tests: the extension's automated regression pack.
#include <cstdio>

void test_Graph();
void test_DotLoader();
void test_EdgeRouter();
void test_LayeredLayout();
void test_Placement();
void test_WindowedLayout();
void test_WindowedGraphView();

int main() {
	test_Graph();
	test_DotLoader();
	test_EdgeRouter();
	test_LayeredLayout();
	test_Placement();
	test_WindowedLayout();
	test_WindowedGraphView();
	std::fprintf(stderr, "tui++graph-tests: all suites passed\n");
	return 0;
}
