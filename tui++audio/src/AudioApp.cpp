#include "AudioApp.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/CheckBox.h>
#include <tui++/Component.h>
#include <tui++/Dimension.h>
#include <tui++/FileChooser.h>
#include <tui++/FlowLayout.h>
#include <tui++/Frame.h>
#include <tui++/KeyStroke.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/MenuSelectionManager.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Orientation.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/SignalWave.h>
#include <tui++/Slider.h>
#include <tui++/StatusBar.h>
#include <tui++/SymbolIcon.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/Timer.h>
#include <tui++/ToggleButton.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/AudioPlayer.h>
#include <tui++/audio/LevelBar.h>
#include <tui++/audio/Microphone.h>
#include <tui++/audio/Sound.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/WindowEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <system_error>
#include <utility>

using namespace tui;

namespace app {

namespace {

constexpr auto MAX_RECORD_SECONDS = 10;
constexpr auto RECORD_TICK = std::chrono::milliseconds(33);
constexpr auto PLAY_TICK = std::chrono::milliseconds(33);

std::filesystem::path home_directory() {
  if (auto const *home = std::getenv("HOME"); home and *home) {
    return home;
  }
  if (auto const *profile = std::getenv("USERPROFILE"); profile and *profile) {
    return profile;
  }
  return std::filesystem::current_path();
}

std::string format_duration(double seconds) {
  auto text = std::array<char, 32> { };
  std::snprintf(text.data(), text.size(), "%.1f s", seconds);
  return text.data();
}

std::string format_position(double position, double duration) {
  auto text = std::array<char, 48> { };
  std::snprintf(text.data(), text.size(), "%.1f / %.1f s", position, duration);
  return text.data();
}

std::shared_ptr<tui::MenuItem> add_item(std::shared_ptr<tui::Menu> const &menu, std::string text, char mnemonic,
                                        std::function<void()> action,
                                        std::optional<tui::KeyStroke> accelerator = std::nullopt) {
  auto item = mnemonic ? tui::make_component<tui::MenuItem>(std::move(text), tui::Char { mnemonic })
                       : tui::make_component<tui::MenuItem>(std::move(text));
  if (accelerator) {
    item->set_accelerator(*accelerator);
  }
  auto weak_menu = std::weak_ptr<tui::Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](tui::ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

std::shared_ptr<tui::RadioButtonMenuItem> add_radio_item(
    std::shared_ptr<tui::Menu> const &menu,
    std::shared_ptr<tui::ButtonGroup> const &group,
    std::string text, char mnemonic, bool selected,
    std::function<void()> action) {
  auto item = mnemonic
                  ? tui::make_component<tui::RadioButtonMenuItem>(
                        std::move(text), tui::Char { mnemonic })
                  : tui::make_component<tui::RadioButtonMenuItem>(
                        std::move(text));
  group->add(item);
  item->set_selected(selected);
  auto weak_menu = std::weak_ptr<tui::Menu> { menu };
  item->add_listener(
      [weak_menu, action = std::move(action)](tui::ActionEvent &) {
        if (auto menu = weak_menu.lock()) {
          menu->set_popup_menu_visible(false);
        }
        action();
      });
  menu->add(item);
  return item;
}

}

AudioApp::AudioApp(std::string backend) :
    backend(std::move(backend)),
    last_directory(std::filesystem::current_path()) {
}

AudioApp::~AudioApp() {
  if (this->record_timer) {
    this->record_timer->stop();
  }
  if (this->play_timer) {
    this->play_timer->stop();
  }
  if (this->microphone) {
    this->microphone->stop();
    this->microphone->close();
  }
  if (this->player) {
    this->player->stop();
    this->player->close();
  }
}

std::shared_ptr<AudioApp> AudioApp::build(std::string backend) {
  auto app = std::shared_ptr<AudioApp>(new AudioApp(std::move(backend)));
  app->build_ui();
  return app;
}

void AudioApp::set_backend(std::string next) {
  this->backend = std::move(next);
  this->rebuild_menu_bar();
  this->apply_metric_sizes();
}

std::optional<std::string> AudioApp::take_backend_request() {
  return std::exchange(this->requested_backend, std::nullopt);
}

void AudioApp::build_ui() {
  this->frame = tui::make_component<tui::Frame>();
  this->frame->add_listener([](tui::WindowEvent &e) {
    if (e.id == tui::WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  this->frame->set_title("tui++audio");
  this->frame->set_name("audio frame");
  this->frame->set_size(screen.get_size());

  this->player = std::make_shared<tui::AudioPlayer>();
  this->player->set_volume(0.8);
  this->microphone = std::make_shared<tui::Microphone>();

  auto content = this->frame->get_content_pane();
  content->set_layout(std::make_shared<tui::BorderLayout>());

  this->open_button = tui::make_component<tui::Button>("Open");
  this->record_button = tui::make_component<tui::ToggleButton>("Record");
  this->play_button = tui::make_component<tui::Button>("Play");
  this->stop_button = tui::make_component<tui::Button>("Stop");
  this->loop_box = tui::make_component<tui::CheckBox>("Loop");
  this->progress = tui::make_component<tui::Slider>(0, 1);
  this->gain = tui::make_component<tui::Slider>(0, 400);
  this->volume = tui::make_component<tui::Slider>(0, 100);
  this->signal = tui::make_component<tui::SignalWave>();
  this->level = tui::make_component<tui::LevelBar>(tui::Orientation::HORIZONTAL);
  this->status = tui::make_component<tui::StatusBar>();

  this->record_button->set_text("Record");
  this->record_button->set_icon(std::make_shared<tui::SymbolIcon>(tui::Symbols::CIRCLE_BLACK));
  this->record_button->set_tool_tip_text("Start or stop recording");
  this->record_button->set_enabled(tui::Microphone::is_available());
  this->play_button->set_icon(std::make_shared<tui::SymbolIcon>(tui::Symbols::TRIANGLE_RIGHT_POINTING_BLACK));
  this->play_button->set_tool_tip_text("Play the current clip");
  this->stop_button->set_icon(std::make_shared<tui::SymbolIcon>(tui::Symbols::SQUARE_SOLID));
  this->stop_button->set_tool_tip_text("Stop playback");
  this->open_button->set_tool_tip_text("Open an audio file");

  this->gain->set_value(100);
  this->gain->set_orientation(tui::Orientation::HORIZONTAL);
  this->gain->set_tool_tip_text("Input gain (0-400%)");
  this->volume->set_value(80);
  this->volume->set_orientation(tui::Orientation::HORIZONTAL);
  this->volume->set_tool_tip_text("Playback volume");
  this->progress->set_orientation(tui::Orientation::HORIZONTAL);
  this->progress->set_enabled(false);

  this->open_button->add_listener([this](tui::ActionEvent &) {
    this->choose_file();
  });
  this->record_button->add_listener([this](tui::ChangeEvent &) {
    this->on_record_toggled();
  });
  this->play_button->add_listener([this](tui::ActionEvent &) {
    this->play_clip();
  });
  this->stop_button->add_listener([this](tui::ActionEvent &) {
    this->stop_playback();
  });
  this->loop_box->add_listener([this](tui::ActionEvent &) {
    this->looping = this->loop_box->is_selected();
    if (this->player) {
      this->player->set_looping(this->looping);
    }
  });
  this->gain->get_model()->add_listener([this](tui::ChangeEvent &) {
    if (this->microphone) {
      this->microphone->set_gain(this->gain->get_value() / 100.0);
    }
  });
  this->volume->get_model()->add_listener([this](tui::ChangeEvent &) {
    if (this->player) {
      this->player->set_volume(this->volume->get_value() / 100.0);
    }
  });
  this->progress->get_model()->add_listener([this](tui::ChangeEvent &) {
    if (this->syncing_progress or not this->clip or not this->player) {
      return;
    }
    this->player->seek(this->progress->get_value() / 1000.0);
  });

  auto controls = tui::make_component<tui::Panel>();
  controls->set_layout(std::make_shared<tui::BoxLayout>(controls.get(), tui::BoxLayout::Y));

  // One glyph cell between the controls in the screen's own units: a cell on
  // the text screen, 16 pixels on the sixel one, where a literal 2 left them
  // touching.
  auto const gap = screen.get_text_metrics()->get_char_width(' ');

  auto actions = tui::make_component<tui::Panel>();
  actions->set_layout(std::make_shared<tui::FlowLayout>(tui::FlowLayout::LEFT, gap, 0));
  actions->add(this->open_button);
  actions->add(this->record_button);
  actions->add(this->play_button);
  actions->add(this->stop_button);
  controls->add(actions);

  auto settings = tui::make_component<tui::Panel>();
  settings->set_layout(std::make_shared<tui::FlowLayout>(tui::FlowLayout::LEFT, gap, 0));
  settings->add(this->gain);
  settings->add(this->volume);
  settings->add(this->loop_box);
  controls->add(settings);
  content->add(controls, tui::BorderLayout::NORTH);

  auto center = tui::make_component<tui::Panel>();
  center->set_layout(std::make_shared<tui::BorderLayout>());
  center->add(this->signal, tui::BorderLayout::NORTH);

  // The wave is the glanceable state; the bar under it keeps the precise
  // level. Both read the same post-gain meter.
  auto meters = tui::make_component<tui::Panel>();
  meters->set_layout(std::make_shared<tui::BorderLayout>());
  meters->add(this->level, tui::BorderLayout::NORTH);
  meters->add(this->progress, tui::BorderLayout::SOUTH);
  center->add(meters, tui::BorderLayout::CENTER);
  content->add(center, tui::BorderLayout::CENTER);
  content->add(this->status, tui::BorderLayout::SOUTH);

  this->record_timer = std::make_unique<tui::Timer>(RECORD_TICK, [this] {
    this->tick_recording();
  });
  this->play_timer = std::make_unique<tui::Timer>(PLAY_TICK, [this] {
    this->tick_playback();
  });

  this->rebuild_menu_bar();
  this->apply_metric_sizes();
  this->set_clip_ui();
  this->set_recording_ui(false);

  this->frame->set_visible(true);
  this->record_button->request_focus(tui::FocusEvent::Cause::ACTIVATION);
}

void AudioApp::rebuild_menu_bar() {
  tui::MenuSelectionManager::single->clear_selected_path();
  auto bar = tui::make_component<tui::MenuBar>();

  auto file_menu = tui::make_component<tui::Menu>("File");
  file_menu->set_mnemonic('F');
  add_item(file_menu, "Open...", 'O', [this] {
    this->choose_file();
  }, tui::KeyStroke { tui::KeyEvent::VK_O, tui::InputEvent::CTRL_DOWN });
  add_item(file_menu, "Exit", 'x', [] {
    terminal.shutdown();
  }, tui::KeyStroke { tui::KeyEvent::VK_Q, tui::InputEvent::CTRL_DOWN });
  bar->add(file_menu);

  auto record_menu = tui::make_component<tui::Menu>("Record");
  record_menu->set_mnemonic('R');
  add_item(record_menu, "Start / Stop", 'R', [this] {
    this->toggle_recording();
  }, tui::KeyStroke { tui::KeyEvent::VK_R, tui::InputEvent::CTRL_DOWN });
  bar->add(record_menu);

  auto playback_menu = tui::make_component<tui::Menu>("Playback");
  playback_menu->set_mnemonic('P');
  add_item(playback_menu, "Play / Pause", 'P', [this] {
    this->toggle_play_pause();
  }, tui::KeyStroke { tui::KeyEvent::VK_P, tui::InputEvent::CTRL_DOWN });
  add_item(playback_menu, "Stop", 'S', [this] {
    this->stop_playback();
  }, tui::KeyStroke { tui::KeyEvent::VK_PERIOD, tui::InputEvent::CTRL_DOWN });
  bar->add(playback_menu);

  auto wave_menu = tui::make_component<tui::Menu>("Wave");
  wave_menu->set_mnemonic('W');
  auto direction_group = std::make_shared<tui::ButtonGroup>();
  auto const direction = this->signal->get_direction();
  add_radio_item(wave_menu, direction_group, "Left to right", 'L',
                 direction == tui::SignalWave::Direction::LEFT_TO_RIGHT,
                 [this] {
                   this->signal->set_direction(
                       tui::SignalWave::Direction::LEFT_TO_RIGHT);
                 });
  add_radio_item(wave_menu, direction_group, "Right to left", 'R',
                 direction == tui::SignalWave::Direction::RIGHT_TO_LEFT,
                 [this] {
                   this->signal->set_direction(
                       tui::SignalWave::Direction::RIGHT_TO_LEFT);
                 });
  bar->add(wave_menu);

  auto laf_menu = tui::laf::create_look_and_feel_menu(
      this->backend, [this](std::string next) {
        this->requested_backend = std::move(next);
        terminal.shutdown();
      });
  bar->add(laf_menu.menu);

  this->frame->set_menu_bar(bar);
  this->direction_group = std::move(direction_group);
  this->laf_choice = std::move(laf_menu);
}

void AudioApp::apply_metric_sizes() {
  auto metrics = screen.get_text_metrics();
  auto const line_height = metrics ? metrics->get_line_height() : 1;
  auto const width = metrics ? 24 * metrics->get_char_width('M') : 24;
  if (this->gain) {
    this->gain->set_preferred_size(tui::Dimension { width, line_height });
  }
  if (this->volume) {
    this->volume->set_preferred_size(tui::Dimension { width, line_height });
  }
  if (this->progress) {
    this->progress->set_preferred_size(tui::Dimension { 0, line_height });
  }
  if (this->status) {
    this->status->set_preferred_size(tui::Dimension { 0, line_height });
  }
}

void AudioApp::toggle_recording() {
  if (this->record_button and this->record_button->is_enabled()) {
    this->record_button->set_selected(not this->record_button->is_selected());
  }
}

void AudioApp::on_record_toggled() {
  if (not this->record_button) {
    return;
  }
  auto const want = this->record_button->is_selected();
  if (want == this->recording) {
    return;
  }
  if (want) {
    if (not this->start_recording()) {
      this->record_button->set_selected(false);
      this->set_recording_ui(false);
    }
  } else {
    this->stop_recording();
  }
}

bool AudioApp::start_recording() {
  if (this->recording) {
    return true;
  }
  if (not tui::Microphone::is_available()) {
    this->show_error("microphone support was not compiled in");
    return false;
  }

  this->stop_playback();
  if (not this->microphone->open() or not this->microphone->start()) {
    auto const error = this->microphone->get_error();
    this->microphone->close();
    this->show_error(error);
    return false;
  }
  this->microphone->set_gain(this->gain ? this->gain->get_value() / 100.0 : 1.0);

  this->recorded.clear();
  this->recorded.reserve(std::size_t(MAX_RECORD_SECONDS) * tui::AUDIO_SAMPLE_RATE * tui::AUDIO_CHANNELS);
  this->recording = true;
  this->signal->set_state(tui::SignalWave::State::LIVE);
  this->set_recording_ui(true);
  this->record_timer->start();
  this->status->set_text(tui::StatusBar::Slot::START, "Recording");
  this->status->set_text(tui::StatusBar::Slot::CENTER, "");
  this->status->set_text(tui::StatusBar::Slot::END, "");
  return true;
}

void AudioApp::stop_recording() {
  if (not this->recording) {
    return;
  }
  this->record_timer->stop();
  // Stop the producer first, then take everything it left in the capture
  // ring. Reading only in the timer's bounded chunks would lose the tail; it
  // can also lose much more when the UI paints slower than the timer period
  // and the ring backs up.
  this->microphone->stop();
  this->drain_microphone();
  this->recording = false;
  this->microphone->close();
  this->signal->set_state(tui::SignalWave::State::IDLE);
  this->signal->set_level(0, 0);
  this->level->set_level(0);
  // Clear the selected state before the UI update: set_text also fires a
  // ChangeEvent, and the listener must not see a selected toggle after the
  // recording flag has been cleared.
  this->record_button->set_selected(false);
  this->set_recording_ui(false);
  this->status->set_text(tui::StatusBar::Slot::CENTER, "");

  if (this->recorded.empty()) {
    this->show_info("nothing was recorded");
    return;
  }
  auto made = tui::Sound::from_samples(std::move(this->recorded));
  this->recorded.clear();
  if (not made) {
    this->show_error("the recording is too long");
    return;
  }

  this->clip = std::move(made);
  this->clip_name = "Recording";
  this->set_clip_ui();
  this->show_info("Recorded " + format_duration(this->clip->get_duration()));
}

void AudioApp::tick_recording() {
  if (not this->recording or not this->microphone) {
    return;
  }

  this->drain_microphone();

  auto const frames = this->recorded.size() / tui::AUDIO_CHANNELS;
  auto const max_frames = std::size_t(MAX_RECORD_SECONDS) * tui::AUDIO_SAMPLE_RATE;
  this->signal->set_level(this->microphone->get_level(),
                          double(frames) / tui::AUDIO_SAMPLE_RATE);
  this->level->set_level(this->microphone->get_level());
  auto text = std::array<char, 64> { };
  std::snprintf(text.data(), text.size(), "Recording %.1f / %d.0 s", double(frames) / tui::AUDIO_SAMPLE_RATE,
                MAX_RECORD_SECONDS);
  this->status->set_text(tui::StatusBar::Slot::CENTER, text.data());

  if (frames >= max_frames) {
    this->stop_recording();
  }
}

void AudioApp::drain_microphone() {
  if (not this->microphone) {
    return;
  }

  // Read until the capture ring is empty. One bounded read per timer tick is
  // not enough when the UI paints slower than the 33 ms period: the ring then
  // accumulates frames and eventually drops the oldest, which makes a clip
  // much shorter than the time the user recorded.
  constexpr auto CHUNK_FRAMES = tui::AUDIO_SAMPLE_RATE / 30;
  auto chunk = std::array<float, CHUNK_FRAMES * tui::AUDIO_CHANNELS> { };
  auto const max_frames = std::size_t(MAX_RECORD_SECONDS) * tui::AUDIO_SAMPLE_RATE;
  while (this->recorded.size() / tui::AUDIO_CHANNELS < max_frames) {
    auto const read = this->microphone->read(chunk);
    if (read == 0) {
      break;
    }
    auto const have = this->recorded.size() / tui::AUDIO_CHANNELS;
    auto const take = std::min<std::size_t>(read, max_frames - have);
    this->recorded.insert(this->recorded.end(), chunk.begin(), chunk.begin() + take * tui::AUDIO_CHANNELS);
    if (take < read) {
      break;
    }
  }
}

void AudioApp::set_recording_ui(bool recording) {
  if (not this->record_button) {
    return;
  }
  this->record_button->set_text(recording ? "Stop" : "Record");
  this->record_button->set_icon(std::make_shared<tui::SymbolIcon>(
      recording ? tui::Symbols::SQUARE_SOLID : tui::Symbols::CIRCLE_BLACK));
  this->record_button->set_tool_tip_text(recording ? "Stop recording" : "Start recording");
  if (this->open_button) {
    this->open_button->set_enabled(not recording);
  }
  if (this->play_button) {
    this->play_button->set_enabled(not recording and this->clip != nullptr);
  }
  if (this->progress) {
    this->progress->set_enabled(not recording and this->clip != nullptr);
  }
  if (this->stop_button and recording) {
    this->stop_button->set_enabled(false);
  }
}

bool AudioApp::play_clip() {
  if (not this->clip or this->recording) {
    return false;
  }
  if (not this->player->is_open() and not this->player->open()) {
    this->show_error(this->player->get_error());
    return false;
  }
  if (this->player->is_playing()) {
    return true;
  }
  if (this->player->is_paused()) {
    this->player->resume();
  } else if (not this->player->play(this->clip, this->looping)) {
    this->show_error(this->player->get_error());
    return false;
  }
  this->play_timer->start();
  this->play_button->set_enabled(false);
  this->stop_button->set_enabled(true);
  this->status->set_text(tui::StatusBar::Slot::END,
                         format_position(this->player->get_position(), this->clip->get_duration()));
  return true;
}

void AudioApp::toggle_play_pause() {
  if (not this->clip or this->recording) {
    return;
  }
  if (not this->player->is_open() or (not this->player->is_playing() and not this->player->is_paused())) {
    this->play_clip();
    return;
  }
  if (this->player->is_playing()) {
    this->player->pause();
    this->play_timer->stop();
    this->play_button->set_enabled(true);
    this->stop_button->set_enabled(true);
    this->status->set_text(tui::StatusBar::Slot::END, "paused");
  } else {
    this->player->resume();
    this->play_timer->start();
    this->play_button->set_enabled(false);
    this->stop_button->set_enabled(true);
  }
}

void AudioApp::stop_playback() {
  if (this->play_timer) {
    this->play_timer->stop();
  }
  if (this->player) {
    this->player->stop();
  }
  this->syncing_progress = true;
  if (this->progress) {
    this->progress->set_value(0);
  }
  this->syncing_progress = false;
  if (this->play_button) {
    this->play_button->set_enabled(this->clip != nullptr and not this->recording);
  }
  if (this->stop_button) {
    this->stop_button->set_enabled(false);
  }
  if (this->status) {
    this->status->set_text(tui::StatusBar::Slot::CENTER, "");
    this->status->set_text(tui::StatusBar::Slot::END, "");
  }
}

void AudioApp::tick_playback() {
  if (not this->player or not this->clip) {
    return;
  }
  if (not this->player->is_playing()) {
    this->play_timer->stop();
    this->play_button->set_enabled(not this->recording);
    this->stop_button->set_enabled(false);
    auto const position = this->player->get_position();
    auto const duration = this->clip->get_duration();
    if (position > 0 and position >= duration - 0.05) {
      this->status->set_text(tui::StatusBar::Slot::END, "ended");
    }
    return;
  }

  auto const position = this->player->get_position();
  this->syncing_progress = true;
  if (this->progress) {
    this->progress->set_value(int(position * 1000));
  }
  this->syncing_progress = false;
  this->status->set_text(tui::StatusBar::Slot::END, format_position(position, this->clip->get_duration()));
}

void AudioApp::set_clip_ui() {
  auto const has_clip = this->clip != nullptr;
  if (this->progress) {
    auto const duration_ms = has_clip ? int(this->clip->get_duration() * 1000.0) : 0;
    this->progress->get_model()->set_maximum(std::max(1, duration_ms));
    this->syncing_progress = true;
    this->progress->set_value(0);
    this->syncing_progress = false;
    this->progress->set_enabled(has_clip and not this->recording);
  }
  if (this->play_button) {
    this->play_button->set_enabled(has_clip and not this->recording);
  }
  if (this->stop_button and not (this->player and this->player->is_playing())) {
    this->stop_button->set_enabled(false);
  }
  if (this->status) {
    if (has_clip) {
      this->status->set_text(tui::StatusBar::Slot::START, this->clip_name.filename().string());
      this->status->set_text(tui::StatusBar::Slot::END, format_duration(this->clip->get_duration()));
    } else {
      this->status->set_text(tui::StatusBar::Slot::START, "No clip");
      this->status->set_text(tui::StatusBar::Slot::END, "");
    }
  }
}

void AudioApp::choose_file() {
  if (this->recording) {
    return;
  }
  auto options = tui::FileChooser::Options { };
  options.filters.push_back(tui::FileChooser::Filter { "", { "wav", "mp3", "flac" } });
  options.recent = { this->last_directory };
  options.favourites = { home_directory() };

  auto picked = tui::FileChooser::show_dialog(this->frame, "Open audio", this->last_directory, options);
  if (not picked) {
    return;
  }
  auto error = std::error_code { };
  this->last_directory = std::filesystem::is_directory(*picked, error) ? *picked : picked->parent_path();
  this->open_file(*picked);
}

void AudioApp::open_file(std::filesystem::path const &path) {
  if (this->recording) {
    return;
  }
  auto sound = tui::Sound::load(path.string());
  if (not sound) {
    this->show_error(tui::Sound::is_decoding_available()
                         ? "cannot read " + path.filename().string()
                         : "this build has no audio decoder");
    return;
  }
  this->stop_playback();
  this->clip = std::move(sound);
  this->clip_name = path;
  this->set_clip_ui();
  this->status->set_text(tui::StatusBar::Slot::CENTER, "");
  this->show_info("Opened " + path.filename().string());
}

void AudioApp::show_error(std::string const &text) {
  if (this->status) {
    this->status->set_message(text, tui::StatusBar::Severity::ERROR);
  }
}

void AudioApp::show_info(std::string const &text) {
  if (this->status) {
    this->status->set_message(text, tui::StatusBar::Severity::INFO);
  }
}

}
