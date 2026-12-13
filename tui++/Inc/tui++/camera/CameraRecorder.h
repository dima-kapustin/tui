#pragma once

#include <tui++/camera/Camera.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace tui::camera {

// Records a Camera and the default Microphone into one Matroska file: H.264
// (libx264, with mpeg4/mjpeg fallbacks) plus uncompressed float PCM audio when
// TUI_ENABLE_AUDIO is on. The recorder owns the devices; the UI only reads
// latest_preview() and get_elapsed() while it runs.
class CameraRecorder {
public:
  CameraRecorder();
  ~CameraRecorder();

  CameraRecorder(CameraRecorder const &) = delete;
  CameraRecorder &operator=(CameraRecorder const &) = delete;

  bool start(std::string const &camera_device,
             std::filesystem::path const &output);
  void stop();

  bool is_recording() const;
  double get_elapsed() const;
  std::string get_error() const;
  std::string get_warning() const;
  std::filesystem::path const &get_output() const;

  std::optional<CameraFrame> latest_preview();

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
