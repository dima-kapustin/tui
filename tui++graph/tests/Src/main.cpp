// tui++graph-tests: the extension's automated regression pack.
#include <cstdio>

void test_Graph();
void test_DotLoader();
void test_EdgeRouter();
void test_LayeredLayout();
void test_Placement();
void test_WindowedLayout();
void test_WindowedGraphView();
void test_WindowedGraphViewUnits();
void test_WindowedGraphViewCenter();
void test_WindowedGraphViewLayout();
void test_WindowedGraphViewKeyboardTraversal();
void test_WindowedGraphViewSelection();
void test_WindowedGraphViewFocus();
void test_WindowedGraphViewSetGraph();
void test_IndexedGraphBuilder();

int main() {
	test_Graph();
	test_DotLoader();
	test_EdgeRouter();
	test_LayeredLayout();
	test_Placement();
	test_WindowedLayout();
	test_WindowedGraphView();
	test_WindowedGraphViewUnits();
	test_WindowedGraphViewCenter();
	test_WindowedGraphViewLayout();
	test_WindowedGraphViewKeyboardTraversal();
	test_WindowedGraphViewSelection();
	test_WindowedGraphViewFocus();
	test_WindowedGraphViewSetGraph();
	test_IndexedGraphBuilder();
	std::fprintf(stderr, "tui++graph-tests: all suites passed\n");
	return 0;
}
