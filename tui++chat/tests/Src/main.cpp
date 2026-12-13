// tui++chat-tests: the automated tests of the extension. Every suite runs
// without a device or a network; the voice app opens those.
//
//   tui++chat-tests        run every suite and exit

#include <cstdio>

void test_VoicePacket();
void test_Opus();
void test_AudioJitterBuffer();
void test_UdpSocket();
void test_VoiceSession();

int main() {
  test_VoicePacket();
  test_Opus();
  test_AudioJitterBuffer();
  test_UdpSocket();
  test_VoiceSession();

  std::fprintf(stderr, "tui++chat-tests: all suites passed\n");
  return 0;
}
