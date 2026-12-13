#pragma once

#include <tui++/video/Camera.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace app {

// Records the core Camera and Microphone into one Matroska file: H.264
// (libx264, with mpeg4/mjpeg fallbacks) plus uncompressed float PCM audio.
// The recorder owns the devices; the UI only reads latest_preview() and
// get_elapsed() while it runs.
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

  std::optional<tui::CameraFrame> latest_preview();

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
