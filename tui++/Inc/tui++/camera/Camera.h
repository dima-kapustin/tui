#pragma once

#include <memory>
#include <optional>
#include <string>

namespace tui {
class Image;
}

namespace tui::camera {

// One decoded camera frame: RGBA pixels and seconds since start().
struct CameraFrame {
  std::shared_ptr<tui::Image const> image;
  double timestamp = 0;
};

// The default video capture device, decoded into RGBA frames through FFmpeg's
// libavdevice. A worker thread decodes; read() blocks until a new frame and
// latest() returns the newest frame without consuming it for a preview.
//
//   - open() takes a platform device spec: dshow `video=NAME` on Windows,
//     a /dev/videoN path on Linux, or an avfoundation index on macOS. An empty
//     spec picks the first video source.
//   - read() is for one consumer, typically the recorder. If it falls behind,
//     it receives the newest frame rather than a queue, so timestamps keep the
//     recording on the wall clock.
//   - latest() is safe to call from the UI thread while read() runs.
class Camera {
public:
  Camera();
  ~Camera();

  Camera(Camera const &) = delete;
  Camera &operator=(Camera const &) = delete;

  // True when the build carries the libavdevice-backed capture
  // (TUI_ENABLE_CAMERA).
  static bool is_available();

  // How much the capture and encoder libraries log to stderr. INFO is their
  // default and carries the encoder banner and, when the encoder closes, the
  // frame report that would print over a running screen.
  enum class LogLevel {
    QUIET,
    PANIC,
    FATAL,
    ERROR,
    WARNING,
    INFO,
    VERBOSE,
    DEBUG,
  };

  // Sets the verbosity of those libraries. A build without them accepts the
  // call and does nothing.
  static void set_log_level(LogLevel level);

  bool open(std::string const &device = {});
  void close();
  bool is_open() const;
  std::string get_error() const;

  bool start();
  void stop();
  bool is_active() const;

  int get_width() const;
  int get_height() const;
  double get_frame_rate() const;

  // Blocks until a new frame is decoded, the camera stops, or no frame has
  // arrived yet. The returned image is shared; the timestamp is in seconds
  // since start().
  std::optional<CameraFrame> read();

  // The latest decoded frame without consuming it, for a live preview.
  std::optional<CameraFrame> latest();

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
