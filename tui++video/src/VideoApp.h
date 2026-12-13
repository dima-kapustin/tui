#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace tui {
class Button;
class CheckBox;
class Frame;
class ImageView;
class Panel;
class Slider;
class StatusBar;
class Timer;
class ToggleButton;
class VideoView;
}

namespace tui::camera {
class CameraRecorder;
}

namespace app {

// The tui++video window: record the camera and microphone into a short
// Matroska file, then play the recording back through VideoView. File > Open
// plays any other video file.
class VideoApp {
public:
  ~VideoApp();

  static std::shared_ptr<VideoApp> build(std::string camera_device = { });

  std::shared_ptr<tui::Frame> get_frame() const {
    return this->frame;
  }

  void open_file(std::filesystem::path const &path);

private:
  VideoApp();

  void build_ui();
  void rebuild_menu_bar();
  void apply_metric_sizes();
  void show_preview();
  void show_playback();

  void toggle_recording();
  void on_record_toggled();
  bool start_recording();
  void stop_recording();
  void tick_recording();
  void set_recording_ui(bool recording);

  void toggle_play_pause();
  void stop_playback();
  void tick_playback();
  void update_play_button();

  void choose_file();
  void show_error(std::string const &text);
  void show_info(std::string const &text);

  std::shared_ptr<tui::Frame> frame;
  std::shared_ptr<tui::Panel> center;
  std::shared_ptr<tui::ImageView> preview;
  std::shared_ptr<tui::VideoView> view;
  std::unique_ptr<tui::camera::CameraRecorder> recorder;

  std::shared_ptr<tui::ToggleButton> record_button;
  std::shared_ptr<tui::Button> open_button;
  std::shared_ptr<tui::Button> play_button;
  std::shared_ptr<tui::Button> stop_button;
  std::shared_ptr<tui::CheckBox> loop_box;
  std::shared_ptr<tui::Slider> progress;
  std::shared_ptr<tui::StatusBar> status;

  std::unique_ptr<tui::Timer> record_timer;
  std::unique_ptr<tui::Timer> play_timer;

  std::filesystem::path last_directory;
  std::filesystem::path current_file;
  std::string camera_device;

  bool recording = false;
  bool showing_preview = true;
  bool syncing_progress = false;
  bool looping = false;
  unsigned preview_counter = 0;
};

}
