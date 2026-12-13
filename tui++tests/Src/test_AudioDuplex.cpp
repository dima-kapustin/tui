// Exercises the duplex device without opening it: the default states, the
// clamps and the non-blocking calls on an unopened device. Real capture and
// playback are only opened by the voice app.
#include <tui++/audio/AudioDuplex.h>

#include <array>
#include <cstdio>
#include <cstdlib>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

void test_AudioDuplex() {
  std::fprintf(stderr, "test_AudioDuplex: device-less duplex defaults\n");

  AudioDuplex duplex;
  CHECK(not duplex.is_open());
  CHECK(not duplex.is_active());
  CHECK(duplex.get_frame_count() == 0);
  CHECK(duplex.get_position() == 0);
  CHECK(duplex.get_input_level() == 0);

  duplex.stop();
  duplex.close();
  CHECK(not duplex.is_open());
  CHECK(not duplex.is_active());

  CHECK(not duplex.start());
  auto buffer = std::array<float, 32> {};
  CHECK(duplex.read(buffer) == 0);
  CHECK(duplex.write(buffer) == 0);

  if (AudioDuplex::is_available()) {
    CHECK(duplex.get_input_gain() == 1.0);
    duplex.set_input_gain(-1.0);
    CHECK(duplex.get_input_gain() == 0.0);
    duplex.set_input_gain(9.0);
    CHECK(duplex.get_input_gain() == 4.0);

    CHECK(duplex.get_volume() == 1.0);
    duplex.set_volume(2.0);
    CHECK(duplex.get_volume() == 1.0);
    duplex.set_volume(-1.0);
    CHECK(duplex.get_volume() == 0.0);
  }

  std::fprintf(stderr, "test_AudioDuplex: ok\n");
}
