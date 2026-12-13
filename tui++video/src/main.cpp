// tui++video - record the camera and microphone into a short Matroska clip,
// then play it back through VideoView. It needs the camera and audio builds
// (TUI_ENABLE_CAMERA, TUI_ENABLE_AUDIO); use sixel for actual video.
//
//   tui++video [text|sixel] [--theme FILE] [--log-events] [--log-ffmpeg]
//              [--preview W[:B]] [--camera SPEC] [FILE]

#include "VideoApp.h"

#include <tui++/Screen.h>
#include <tui++/camera/Camera.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

using namespace tui;

namespace {

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [text|sixel] [--theme FILE] [--log-events] [--log-ffmpeg]\n"
               "       [--preview W[:B]] [--camera SPEC] [FILE]\n"
               "\n"
               "  text          cell-based escape-sequence terminal (default; block art)\n"
               "  sixel         pixel-based sixel terminal (the video backend)\n"
               "  --theme FILE  a .tui theme file (default: built-in)\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "  --log-ffmpeg  let the capture and encoder libraries log over the screen\n"
               "  --preview W[:B]  downscale the preview to W px at B bits per channel\n"
               "                    (default 640:6; B omitted keeps full color)\n"
               "  --camera SPEC the capture device spec; the first camera is used by default\n"
               "  FILE          open a video file on startup\n"
               "\n"
               "The record toggle captures the camera and the microphone for up to\n"
               "10 seconds; Stop finalizes the file and opens it in VideoView for\n"
               "playback. File > Open plays any other video.\n",
               program);
  return 1;
}

// Parses the --preview value: a width in pixels, optionally followed by the
// color depth per channel. A width of 0 keeps the captured size.
bool parse_preview(std::string_view value, int &width, int &color_bits) {
  auto w = 0;
  auto b = 8;
  auto consumed = 0;
  auto const text = std::string { value };
  auto const fields = std::sscanf(text.c_str(), "%d:%d%n", &w, &b, &consumed);
  if (fields < 1 or consumed != int(text.size()) or w < 0 or b < 1 or b > 8) {
    return false;
  }
  width = w;
  color_bits = b;
  return true;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto log_ffmpeg = false;
  auto type = std::string { "text" };
  auto theme = std::string { };
  auto camera = std::string { };
  auto file = std::string { };
  auto preview_width = app::DEFAULT_PREVIEW_WIDTH;
  auto preview_color_bits = app::DEFAULT_PREVIEW_COLOR_BITS;

  for (auto i = 1; i < argc; ++i) {
    auto const arg = std::string_view { argv[i] };
    if (arg == "text" or arg == "sixel") {
      type = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else if (arg == "--log-ffmpeg") {
      log_ffmpeg = true;
    } else if (arg == "--help" or arg == "-h") {
      usage(argv[0]);
      return 0;
    } else if (arg == "--theme" and i + 1 < argc) {
      theme = argv[++i];
    } else if (arg.starts_with("--theme=")) {
      theme = arg.substr(8);
    } else if (arg == "--preview" and i + 1 < argc) {
      if (not parse_preview(argv[++i], preview_width, preview_color_bits)) {
        return usage(argv[0]);
      }
    } else if (arg.starts_with("--preview=")) {
      if (not parse_preview(arg.substr(10), preview_width, preview_color_bits)) {
        return usage(argv[0]);
      }
    } else if (arg == "--camera" and i + 1 < argc) {
      camera = argv[++i];
    } else if (arg.starts_with("--camera=")) {
      camera = arg.substr(9);
    } else if (not arg.starts_with("-") and file.empty()) {
      file = arg;
    } else {
      return usage(argv[0]);
    }
  }

  // The camera and encoder libraries log over the screen: the encoder banner
  // and frame report, and dshow's dropped-frame warning. Recording failures
  // reach the StatusBar through CameraRecorder, so stay quiet unless asked.
  tui::camera::Camera::set_log_level(log_ffmpeg ? tui::camera::Camera::LogLevel::INFO
                                                : tui::camera::Camera::LogLevel::QUIET);

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[tui++video] event logging enabled (backend: " << type << ')');
  }

  if (not theme.empty() and not std::filesystem::exists(theme)) {
    std::fprintf(stderr, "theme '%s' not found; using the built-in theme\n", theme.c_str());
    theme.clear();
  }

  terminal.set_type(type);
  screen.get_look_and_feel()->load_theme(theme);
  if (type != "sixel") {
    std::fprintf(stderr, "tui++video: video renders as block art on the text backend; use sixel for video\n");
  }

  auto app = app::VideoApp::build(std::move(camera), preview_width, preview_color_bits);
  if (not file.empty()) {
    app->open_file(file);
  }

  terminal.run_event_loop();
  app.reset();
  return 0;
}
