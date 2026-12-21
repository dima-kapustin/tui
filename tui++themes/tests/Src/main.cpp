// tui++themes-tests: the editor's model and paint tests.
//
// The suites check a document loaded from text, the view nodes the model
// builds, the actions a hovered row offers, the in-place rename the name
// column commits, the value renderer's swatch and indent, a preview sample's
// pointer events, and the edited-theme preview/apply separation. Run without
// arguments; the process exits 0 when every assertion holds.
//
// Run the pack by hand with stdout redirected (`> /dev/null`): the text screen
// takes its geometry from the console on stdout, while the paint suites assume
// the 80x24 fallback a non-console stdout selects. stderr keeps the suite log
// visible; the build's regression targets capture stdout already.

#include <cstdio>

void test_EditorModel();
void test_ValueCellPaint();
void test_PreviewCombo();
void test_RowActionClicks();
void test_PreviewTheme();

int main() {
  setvbuf(stderr, nullptr, _IONBF, 0);
  setvbuf(stdout, nullptr, _IONBF, 0);

  test_EditorModel();
  test_ValueCellPaint();
  test_PreviewCombo();
  test_RowActionClicks();
  test_PreviewTheme();

  std::fprintf(stderr, "tui++themes-tests: ok\n");
  return 0;
}
