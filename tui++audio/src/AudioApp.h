#pragma once

#include <tui++/lookandfeel/LiveSwitch.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tui {
class AudioPlayer;
class Button;
class ButtonGroup;
class CheckBox;
class Frame;
class LevelBar;
class SignalWave;
class Microphone;
class Slider;
class Sound;
class StatusBar;
class Timer;
class ToggleButton;
}

namespace tui::app {

// The tui++audio window: one record toggle, one play button for the current
// clip, and File > Open for WAV/MP3/FLAC through the miniaudio decoder.
class AudioApp {
public:
  ~AudioApp();

  static std::shared_ptr<AudioApp> build(std::string backend);

  std::shared_ptr<Frame> get_frame() const {
    return this->frame;
  }

  // Loads a sound file into the current clip. The app uses the same path for
  // the file passed on the command line.
  void open_file(std::filesystem::path const &path);

  // The host calls set_backend after Terminal::set_type, then walks the UI
  // tree and reattaches the frame.
  void set_backend(std::string backend);
  std::optional<std::string> take_backend_request();

private:
  explicit AudioApp(std::string backend);

  void build_ui();
  void rebuild_menu_bar();
  void apply_metric_sizes();

  void toggle_recording();
  void on_record_toggled();
  bool start_recording();
  void stop_recording();
  void tick_recording();
  void drain_microphone();
  void set_recording_ui(bool recording);

  bool play_clip();
  void toggle_play_pause();
  void stop_playback();
  void tick_playback();
  void set_clip_ui();

  void choose_file();
  void show_error(std::string const &text);
  void show_info(std::string const &text);

  std::string backend;
  std::shared_ptr<Frame> frame;
  std::shared_ptr<AudioPlayer> player;
  std::shared_ptr<Microphone> microphone;
  std::shared_ptr<Sound> clip;
  std::vector<float> recorded;

  std::shared_ptr<ToggleButton> record_button;
  std::shared_ptr<Button> open_button;
  std::shared_ptr<Button> play_button;
  std::shared_ptr<Button> stop_button;
  std::shared_ptr<CheckBox> loop_box;
  std::shared_ptr<Slider> progress;
  std::shared_ptr<Slider> gain;
  std::shared_ptr<Slider> volume;
  std::shared_ptr<SignalWave> signal;
  std::shared_ptr<LevelBar> level;
  std::shared_ptr<StatusBar> status;

  laf::LookAndFeelMenu laf_choice;
  std::shared_ptr<ButtonGroup> direction_group;
  std::optional<std::string> requested_backend;

  std::unique_ptr<Timer> record_timer;
  std::unique_ptr<Timer> play_timer;

  std::filesystem::path last_directory;
  std::filesystem::path clip_name;

  bool recording = false;
  bool syncing_progress = false;
  bool looping = false;
};

}
