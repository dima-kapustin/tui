// Exercises the camera resource without opening a device: the default states
// and the blocking read's stopped result. Real capture is only opened by the
// video app and the probes.
#include <tui++/video/Camera.h>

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

void test_Camera() {
  std::fprintf(stderr, "test_Camera: device-less camera defaults\n");

  Camera camera;
  CHECK(not camera.is_open());
  CHECK(not camera.is_active());
  CHECK(camera.get_width() == 0);
  CHECK(camera.get_height() == 0);
  CHECK(camera.get_frame_rate() == 0);
  CHECK(not camera.read());
  CHECK(not camera.latest());

  camera.stop();
  camera.close();
  CHECK(not camera.is_open());
  CHECK(not camera.is_active());

  std::fprintf(stderr, "test_Camera: ok\n");
}
