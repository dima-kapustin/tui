// tui++effects-tests: the extension's automated regression pack.
//
// Run the pack by hand with stdout redirected (`> /dev/null`): the text screen
// takes its geometry from the console on stdout, while the text effect paint
// suite assumes the 80x24 fallback a non-console stdout selects. stderr keeps
// the suite log visible; the build's regression targets capture stdout
// already.
#include <cstdio>

void test_EffectHelpers();
void test_EffectManager();
void test_ComponentPlugins();
void test_Wipe();
void test_Sweep();
void test_Decrypt();
void test_TextEffectView();
void test_TextEffectPlugins();
void test_MarkdownEffectPlugin();

int main() {
  test_EffectHelpers();
  test_EffectManager();
  test_ComponentPlugins();
  test_Wipe();
  test_Sweep();
  test_Decrypt();
  test_TextEffectView();
  test_TextEffectPlugins();
  test_MarkdownEffectPlugin();
  std::fprintf(stderr, "tui++effects-tests: all suites passed\n");
  return 0;
}
