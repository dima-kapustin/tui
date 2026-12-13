#include "VideoApp.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/Char.h>
#include <tui++/CheckBox.h>
#include <tui++/Component.h>
#include <tui++/Dimension.h>
#include <tui++/FileChooser.h>
#include <tui++/FlowLayout.h>
#include <tui++/Frame.h>
#include <tui++/ImageView.h>
#include <tui++/KeyStroke.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Orientation.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/Slider.h>
#include <tui++/StatusBar.h>
#include <tui++/SymbolIcon.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/Timer.h>
#include <tui++/ToggleButton.h>
#include <tui++/camera/Camera.h>
#include <tui++/camera/CameraRecorder.h>
#include <tui++/video/VideoView.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/WindowEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <system_error>
#include <utility>

using namespace tui;

namespace app {

namespace {

constexpr auto MAX_RECORD_SECONDS = 10.0;
constexpr auto UI_TICK = std::chrono::milliseconds(33);

std::filesystem::path home_directory() {
  if (auto const *home = std::getenv("HOME"); home and *home) {
    return home;
  }
  if (auto const *profile = std::getenv("USERPROFILE"); profile and *profile) {
    return profile;
  }
  return std::filesystem::current_path();
}

std::string format_seconds(double seconds) {
  auto text = std::array<char, 32> { };
  std::snprintf(text.data(), text.size(), "%.1f s", seconds);
  return text.data();
}

std::string format_position(double position, double duration) {
  auto text = std::array<char, 48> { };
  std::snprintf(text.data(), text.size(), "%.1f / %.1f s", position, duration);
  return text.data();
}

std::string format_size(std::uintmax_t bytes) {
  auto text = std::array<char, 32> { };
  if (bytes >= 1024 * 1024) {
    std::snprintf(text.data(), text.size(), "%.1f MB", double(bytes) / (1024 * 1024));
  } else if (bytes >= 1024) {
    std::snprintf(text.data(), text.size(), "%.0f KB", double(bytes) / 1024);
  } else {
    std::snprintf(text.data(), text.size(), "%llu bytes", static_cast<unsigned long long>(bytes));
  }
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

}

VideoApp::VideoApp() :
    last_directory(std::filesystem::current_path()) {
}

VideoApp::~VideoApp() {
  if (this->record_timer) {
    this->record_timer->stop();
  }
  if (this->play_timer) {
    this->play_timer->stop();
  }
  if (this->recorder) {
    this->recorder->stop();
  }
  if (this->view) {
    this->view->close();
  }
}

std::shared_ptr<VideoApp> VideoApp::build(std::string camera_device,
                                          int preview_width,
                                          int preview_color_bits) {
  auto app = std::shared_ptr<VideoApp>(new VideoApp());
  app->camera_device = std::move(camera_device);
  app->preview_width = preview_width;
  app->preview_color_bits = preview_color_bits;
  app->build_ui();
  return app;
}

void VideoApp::build_ui() {
  this->frame = tui::make_component<tui::Frame>();
  this->frame->add_listener([](tui::WindowEvent &e) {
    if (e.id == tui::WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  this->frame->set_title("tui++video");
  this->frame->set_name("video frame");
  this->frame->set_size(screen.get_size());

  auto content = this->frame->get_content_pane();
  content->set_layout(std::make_shared<tui::BorderLayout>());

  this->preview = tui::make_component<tui::ImageView>();
  this->preview->set_name("camera preview");
  // The sixel pass encodes every painted pixel: showing the 640-px preview at
  // its own size is sharper than enlarging it and costs a smaller tile.
  this->preview->set_image_scale(tui::ImageScale::SCALE_DOWN);
  this->view = tui::make_component<tui::VideoView>();
  this->view->set_name("video view");

  this->center = tui::make_component<tui::Panel>();
  this->center->set_layout(std::make_shared<tui::BorderLayout>());
  this->center->add(this->preview, tui::BorderLayout::CENTER);

  this->open_button = tui::make_component<tui::Button>("Open");
  this->record_button = tui::make_component<tui::ToggleButton>("Record");
  this->play_button = tui::make_component<tui::Button>("Play");
  this->stop_button = tui::make_component<tui::Button>("Stop");
  this->loop_box = tui::make_component<tui::CheckBox>("Loop");
  this->progress = tui::make_component<tui::Slider>(0, 1);
  this->status = tui::make_component<tui::StatusBar>();

  this->record_button->set_icon(std::make_shared<tui::SymbolIcon>(tui::Symbols::CIRCLE_BLACK));
  this->record_button->set_tool_tip_text("Start or stop recording");
  this->record_button->set_enabled(tui::camera::Camera::is_available());
  this->play_button->set_icon(std::make_shared<tui::SymbolIcon>(tui::Symbols::TRIANGLE_RIGHT_POINTING_BLACK));
  this->play_button->set_tool_tip_text("Play or pause the video");
  this->stop_button->set_icon(std::make_shared<tui::SymbolIcon>(tui::Symbols::SQUARE_SOLID));
  this->stop_button->set_tool_tip_text("Stop playback and return to the start");
  this->open_button->set_tool_tip_text("Open a video file");

  this->progress->set_orientation(tui::Orientation::HORIZONTAL);
  this->progress->set_enabled(false);

  this->open_button->add_listener([this](tui::ActionEvent &) {
    this->choose_file();
  });
  this->record_button->add_listener([this](tui::ChangeEvent &) {
    this->on_record_toggled();
  });
  this->play_button->add_listener([this](tui::ActionEvent &) {
    this->toggle_play_pause();
  });
  this->stop_button->add_listener([this](tui::ActionEvent &) {
    this->stop_playback();
  });
  this->loop_box->add_listener([this](tui::ActionEvent &) {
    this->looping = this->loop_box->is_selected();
    if (this->view) {
      this->view->set_looping(this->looping);
    }
  });
  this->progress->get_model()->add_listener([this](tui::ChangeEvent &) {
    if (this->syncing_progress or this->recording or not this->view) {
      return;
    }
    if (this->view->get_state() == tui::VideoView::State::CLOSED or
        this->view->get_state() == tui::VideoView::State::ERROR) {
      return;
    }
    this->view->seek(this->progress->get_value() / 1000.0);
  });

  auto controls = tui::make_component<tui::Panel>();
  controls->set_layout(std::make_shared<tui::BoxLayout>(controls.get(), tui::BoxLayout::Y));

  // One glyph cell between the buttons in the screen's own units: a cell on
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
  settings->add(this->loop_box);
  controls->add(settings);
  content->add(controls, tui::BorderLayout::NORTH);

  this->center->add(this->progress, tui::BorderLayout::SOUTH);
  content->add(this->center, tui::BorderLayout::CENTER);
  content->add(this->status, tui::BorderLayout::SOUTH);

  this->record_timer = std::make_unique<tui::Timer>(UI_TICK, [this] {
    this->tick_recording();
  });
  this->play_timer = std::make_unique<tui::Timer>(UI_TICK, [this] {
    this->tick_playback();
  });

  this->rebuild_menu_bar();
  this->apply_metric_sizes();
  this->set_recording_ui(false);
  this->update_play_button();
  this->status->set_text(tui::StatusBar::Slot::START, "No video");
  this->status->set_text(tui::StatusBar::Slot::CENTER, "Record a clip or open a video");

  this->frame->set_visible(true);
  this->record_button->request_focus(tui::FocusEvent::Cause::ACTIVATION);
}

void VideoApp::rebuild_menu_bar() {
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

  this->frame->set_menu_bar(bar);
}

void VideoApp::apply_metric_sizes() {
  auto metrics = screen.get_text_metrics();
  auto const line_height = metrics ? metrics->get_line_height() : 1;
  if (this->progress) {
    this->progress->set_preferred_size(tui::Dimension { 0, line_height });
  }
  if (this->status) {
    this->status->set_preferred_size(tui::Dimension { 0, line_height });
  }
}

void VideoApp::show_preview() {
  if (not this->showing_preview) {
    if (this->view and this->view->get_state() != tui::VideoView::State::CLOSED) {
      this->view->close();
    }
    if (this->view and this->view->get_parent() == this->center) {
      this->center->remove(this->view);
    }
    this->center->add(this->preview, tui::BorderLayout::CENTER);
    this->showing_preview = true;
    this->preview->request_focus(tui::FocusEvent::Cause::ACTIVATION);
  }
}

void VideoApp::show_playback() {
  if (this->showing_preview) {
    if (this->preview and this->preview->get_parent() == this->center) {
      this->center->remove(this->preview);
    }
    this->center->add(this->view, tui::BorderLayout::CENTER);
    this->showing_preview = false;
    this->view->request_focus(tui::FocusEvent::Cause::ACTIVATION);
  }
}

void VideoApp::toggle_recording() {
  if (this->record_button and this->record_button->is_enabled()) {
    this->record_button->set_selected(not this->record_button->is_selected());
  }
}

void VideoApp::on_record_toggled() {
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

bool VideoApp::start_recording() {
  if (this->recording) {
    return true;
  }
  if (not tui::camera::Camera::is_available()) {
    this->show_error("camera support was not compiled in");
    return false;
  }

  this->play_timer->stop();
  this->show_preview();
  this->preview->set_image(nullptr);

  auto const stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  auto const output = std::filesystem::temp_directory_path() /
                      ("tui++video-" + std::to_string(stamp) + ".mkv");

  this->recorder = std::make_unique<tui::camera::CameraRecorder>();
  this->recorder->set_preview_format(this->preview_width, this->preview_color_bits);
  if (not this->recorder->start(this->camera_device, output)) {
    this->show_error(this->recorder->get_error());
    return false;
  }

  this->recording = true;
  this->current_file = output;
  this->next_status_at = 0;
  this->set_recording_ui(true);
  // The preview repaints on its own timer, not from an input burst: paint as
  // soon as the loop is free instead of waiting out the frame clock.
  this->saved_repaint_interval = screen.get_repaint_interval();
  screen.set_repaint_interval(std::chrono::milliseconds::zero());
  this->record_timer->start();
  this->status->set_text(tui::StatusBar::Slot::START, output.filename().string());
  this->status->set_text(tui::StatusBar::Slot::CENTER, "");
  this->status->set_text(tui::StatusBar::Slot::END, "");
  if (not this->recorder->get_warning().empty()) {
    this->show_info(this->recorder->get_warning());
  }
  return true;
}

void VideoApp::tick_recording() {
  if (not this->recording or not this->recorder) {
    return;
  }
  if (not this->recorder->get_error().empty()) {
    this->stop_recording();
    return;
  }

  // Pull whatever the camera published since the last tick. The same image
  // pointer means nothing new arrived; repainting it would only re-encode
  // identical sixel tiles.
  if (auto frame = this->recorder->latest_preview();
      frame and frame->image and frame->image != this->preview->get_image()) {
    this->preview->set_image(frame->image);
  }

  auto const elapsed = this->recorder->get_elapsed();

  // How long ago the frame left the device: decode, sampling and display lag.
  // A growing value means the UI path, not the capture, is behind. The event
  // log carries it on every tick because a small sixel window can clip the
  // status bar, and the line's cadence shows the tick rate the loop holds.
  auto age = std::array<char, 48> { };
  std::snprintf(age.data(), age.size(), "preview %.0f ms",
                this->recorder->get_preview_age() * 1000.0);
  log_event_ln("age: " << age.data());

  // The status strip is a sixel tile of its own: repaint it a few times a
  // second, not on every frame, so most passes encode the picture alone.
  if (elapsed >= this->next_status_at) {
    this->next_status_at = elapsed + 0.25;
    auto text = std::array<char, 64> { };
    std::snprintf(text.data(), text.size(), "Recording %.1f / %.1f s", elapsed,
                  MAX_RECORD_SECONDS);
    this->status->set_text(tui::StatusBar::Slot::CENTER, text.data());
    this->status->set_text(tui::StatusBar::Slot::END, age.data());
  }
  if (elapsed >= MAX_RECORD_SECONDS) {
    this->stop_recording();
  }
}

void VideoApp::stop_recording() {
  if (not this->recording) {
    return;
  }
  this->record_timer->stop();
  screen.set_repaint_interval(this->saved_repaint_interval);
  this->recording = false;
  this->record_button->set_selected(false);
  this->set_recording_ui(false);

  auto error = std::string { };
  auto warning = std::string { };
  if (this->recorder) {
    this->recorder->stop();
    error = this->recorder->get_error();
    warning = this->recorder->get_warning();
  }
  this->status->set_text(tui::StatusBar::Slot::CENTER, "");
  this->status->set_text(tui::StatusBar::Slot::END, "");

  auto const output = this->current_file;
  auto size_error = std::error_code { };
  auto size = std::filesystem::file_size(output, size_error);
  if (size_error) {
    size = 0; // file_size reports uintmax_t(-1) on failure
  }
  this->show_playback();
  this->view->close();
  if (output.empty() or not this->view->open(output.string())) {
    this->show_error(not error.empty() ? error : this->view->get_error());
    this->update_play_button();
    return;
  }

  this->view->set_looping(this->looping);
  this->view->play();
  this->syncing_progress = true;
  this->progress->get_model()->set_maximum(
      std::max(1, int(this->view->get_duration() * 1000.0)));
  this->progress->set_value(0);
  this->syncing_progress = false;
  this->progress->set_enabled(true);
  this->play_timer->start();
  this->status->set_text(tui::StatusBar::Slot::START, output.filename().string());
  this->status->set_text(tui::StatusBar::Slot::END, format_seconds(this->view->get_duration()));
  this->update_play_button();
  if (not error.empty()) {
    this->show_error(error);
  } else if (not warning.empty()) {
    this->show_info(warning);
  } else {
    // The recording's stats, in the StatusBar instead of libx264's stderr
    // report (see main.cpp).
    auto info = "Recorded " + format_seconds(this->view->get_duration());
    if (size > 0) {
      info += ", " + format_size(size);
    }
    this->show_info(info);
  }
}

void VideoApp::set_recording_ui(bool recording) {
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
    this->play_button->set_enabled(not recording and not this->showing_preview);
  }
  if (this->stop_button) {
    this->stop_button->set_enabled(not recording and not this->showing_preview);
  }
  if (this->progress) {
    this->progress->set_enabled(not recording and not this->showing_preview);
  }
}

void VideoApp::toggle_play_pause() {
  if (not this->view or this->recording) {
    return;
  }
  auto const state = this->view->get_state();
  if (state == tui::VideoView::State::PLAYING) {
    this->view->pause();
    this->play_timer->stop();
    this->update_play_button();
    this->status->set_text(tui::StatusBar::Slot::END, "paused");
  } else if (state == tui::VideoView::State::PAUSED or
             state == tui::VideoView::State::ENDED) {
    this->view->play();
    this->play_timer->start();
    this->update_play_button();
  }
}

void VideoApp::stop_playback() {
  if (not this->view or this->recording) {
    return;
  }
  if (this->view->get_state() == tui::VideoView::State::CLOSED or
      this->view->get_state() == tui::VideoView::State::ERROR) {
    return;
  }
  if (this->view->get_state() == tui::VideoView::State::ENDED) {
    // seek() re-arms an ended view as playing; pause after it so Stop really
    // lands on the first frame.
    this->view->seek(0);
    this->view->pause();
  } else {
    this->view->pause();
    this->view->seek(0);
  }
  this->play_timer->stop();
  this->syncing_progress = true;
  this->progress->set_value(0);
  this->syncing_progress = false;
  this->status->set_text(tui::StatusBar::Slot::END, "0.0 s");
  this->update_play_button();
}

void VideoApp::tick_playback() {
  if (not this->view or this->recording) {
    return;
  }
  auto const state = this->view->get_state();
  if (state == tui::VideoView::State::PLAYING) {
    auto const position = this->view->get_position();
    auto const duration = this->view->get_duration();
    this->syncing_progress = true;
    this->progress->set_value(int(position * 1000.0));
    this->syncing_progress = false;
    this->status->set_text(tui::StatusBar::Slot::END, format_position(position, duration));
  } else if (state == tui::VideoView::State::ENDED) {
    this->play_timer->stop();
    this->status->set_text(tui::StatusBar::Slot::END, "ended");
    this->update_play_button();
  } else if (state == tui::VideoView::State::CLOSED or
             state == tui::VideoView::State::ERROR) {
    this->play_timer->stop();
    this->update_play_button();
  }
}

void VideoApp::update_play_button() {
  if (not this->play_button or not this->view) {
    return;
  }
  auto const state = this->view->get_state();
  auto const has_video = state != tui::VideoView::State::CLOSED and
                         state != tui::VideoView::State::ERROR;
  this->play_button->set_enabled(has_video and not this->recording);
  this->play_button->set_text(state == tui::VideoView::State::PLAYING ? "Pause" : "Play");
  if (this->stop_button) {
    this->stop_button->set_enabled(has_video and not this->recording);
  }
  if (this->progress) {
    this->progress->set_enabled(has_video and not this->recording);
  }
}

void VideoApp::choose_file() {
  if (this->recording) {
    return;
  }
  auto options = tui::FileChooser::Options { };
  options.filters.push_back(tui::FileChooser::Filter {
    "", { "mp4", "mkv", "webm", "avi", "mov", "m4v" } });
  options.recent = { this->last_directory };
  options.favourites = { home_directory() };

  auto picked = tui::FileChooser::show_dialog(this->frame, "Open video", this->last_directory, options);
  if (not picked) {
    return;
  }
  auto error = std::error_code { };
  this->last_directory = std::filesystem::is_directory(*picked, error) ? *picked : picked->parent_path();
  this->open_file(*picked);
}

void VideoApp::open_file(std::filesystem::path const &path) {
  if (this->recording) {
    return;
  }
  this->play_timer->stop();
  this->show_playback();
  if (not this->view->open(path.string())) {
    this->show_error(this->view->get_error());
    this->update_play_button();
    return;
  }
  this->current_file = path;
  this->view->set_looping(this->looping);
  this->view->play();
  this->syncing_progress = true;
  this->progress->get_model()->set_maximum(
      std::max(1, int(this->view->get_duration() * 1000.0)));
  this->progress->set_value(0);
  this->syncing_progress = false;
  this->play_timer->start();
  this->status->set_text(tui::StatusBar::Slot::START, path.filename().string());
  this->status->set_text(tui::StatusBar::Slot::END, format_seconds(this->view->get_duration()));
  this->update_play_button();
  this->status->set_text(tui::StatusBar::Slot::CENTER, "");
  this->show_info("Opened " + path.filename().string());
}

void VideoApp::show_error(std::string const &text) {
  if (this->status) {
    this->status->set_message(text, tui::StatusBar::Severity::ERROR);
  }
}

void VideoApp::show_info(std::string const &text) {
  if (this->status) {
    this->status->set_message(text, tui::StatusBar::Severity::INFO);
  }
}

}
