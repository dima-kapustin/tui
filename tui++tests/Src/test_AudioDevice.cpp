// Exercises device enumeration and the named-open paths without opening a
// device: the lists may be empty on a machine without a sound server, so only
// their shape is checked, and a name that cannot exist fails with an error.
#include <tui++/audio/AudioDevice.h>
#include <tui++/audio/AudioDuplex.h>
#include <tui++/audio/AudioPlayer.h>
#include <tui++/audio/Microphone.h>

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

void test_AudioDevice() {
  std::fprintf(stderr, "test_AudioDevice: enumeration and named opens\n");

  auto const inputs = get_input_devices();
  auto const outputs = get_output_devices();
  for (auto const &device : inputs) {
    CHECK(not device.name.empty());
  }
  for (auto const &device : outputs) {
    CHECK(not device.name.empty());
  }

  auto const missing = std::string {"tui++ device that does not exist"};
  if (Microphone::is_available()) {
    auto microphone = Microphone {};
    CHECK(not microphone.open(missing));
    CHECK(not microphone.get_error().empty());
  }
  if (AudioPlayer::is_available()) {
    auto player = AudioPlayer {};
    CHECK(not player.open(missing));
    CHECK(not player.get_error().empty());
  }
  if (AudioDuplex::is_available()) {
    auto duplex = AudioDuplex {};
    CHECK(not duplex.open(missing, missing));
    CHECK(not duplex.get_error().empty());
  }

  std::fprintf(stderr, "test_AudioDevice: ok\n");
}
