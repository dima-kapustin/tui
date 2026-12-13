// Exercises the camera resources without opening a device: the default states
// and the blocking read's stopped result. Real capture is only opened by the
// video app and the probes.
#include <tui++/camera/Camera.h>
#include <tui++/camera/CameraRecorder.h>

#include <cstdio>
#include <cstdlib>

using namespace tui::camera;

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

  // The preview format and age stay inert without a device.
  camera.set_preview_format(640, 6);
  CHECK(camera.get_frame_age() == 0);

  // The recorder's defaults hold without a device, exactly like the camera's.
  CameraRecorder recorder;
  CHECK(not recorder.is_recording());
  CHECK(recorder.get_elapsed() == 0);
  CHECK(recorder.get_preview_age() == 0);
  CHECK(recorder.get_output().empty());
  CHECK(not recorder.latest_preview());

  std::fprintf(stderr, "test_Camera: ok\n");
}
