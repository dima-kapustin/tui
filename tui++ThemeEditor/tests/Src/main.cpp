// ThemeEditorTests: the editor's model and paint tests.
//
// The suites check a document loaded from text, the view nodes the model
// builds, the actions a hovered row offers, the in-place rename the name
// column commits, and the value renderer's swatch and indent. Run without
// arguments; the process exits 0 when every assertion holds.

#include <cstdio>

void test_EditorModel();
void test_ValueCellPaint();
void test_RowActionClicks();

int main() {
  setvbuf(stderr, nullptr, _IONBF, 0);
  setvbuf(stdout, nullptr, _IONBF, 0);

  test_EditorModel();
  test_ValueCellPaint();
  test_RowActionClicks();

  std::fprintf(stderr, "ThemeEditorTests: ok\n");
  return 0;
}
