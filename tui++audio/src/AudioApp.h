#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace tui {
class AudioPlayer;
class Button;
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

namespace app {

// The tui++audio window: one record toggle, one play button for the current
// clip, and File > Open for WAV/MP3/FLAC through the miniaudio decoder.
class AudioApp {
public:
  ~AudioApp();

  static std::shared_ptr<AudioApp> build();

  std::shared_ptr<tui::Frame> get_frame() const {
    return this->frame;
  }

  // Loads a sound file into the current clip. The app uses the same path for
  // the file passed on the command line.
  void open_file(std::filesystem::path const &path);

private:
  AudioApp();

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

  std::shared_ptr<tui::Frame> frame;
  std::shared_ptr<tui::AudioPlayer> player;
  std::shared_ptr<tui::Microphone> microphone;
  std::shared_ptr<tui::Sound> clip;
  std::vector<float> recorded;

  std::shared_ptr<tui::ToggleButton> record_button;
  std::shared_ptr<tui::Button> open_button;
  std::shared_ptr<tui::Button> play_button;
  std::shared_ptr<tui::Button> stop_button;
  std::shared_ptr<tui::CheckBox> loop_box;
  std::shared_ptr<tui::Slider> progress;
  std::shared_ptr<tui::Slider> gain;
  std::shared_ptr<tui::Slider> volume;
  std::shared_ptr<tui::SignalWave> signal;
  std::shared_ptr<tui::LevelBar> level;
  std::shared_ptr<tui::StatusBar> status;

  std::unique_ptr<tui::Timer> record_timer;
  std::unique_ptr<tui::Timer> play_timer;

  std::filesystem::path last_directory;
  std::filesystem::path clip_name;

  bool recording = false;
  bool syncing_progress = false;
  bool looping = false;
};

}
