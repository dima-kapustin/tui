// tui++audio - record a short microphone clip, play it back, or open an audio
// file. The program is the audio-only consumer of the library: it is built
// without TUI_ENABLE_VIDEO, so Sound decodes through miniaudio and the
// executable needs no FFmpeg runtime.
//
//   tui++audio [text|sixel] [--theme FILE] [--log-events] [FILE]

#include "AudioApp.h"

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/lookandfeel/LiveSwitch.h>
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
               "usage: %s [text|sixel] [--theme FILE] [--log-events] [FILE]\n"
               "\n"
               "  text          cell-based escape-sequence terminal (default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --theme FILE  a .tui theme file (default: built-in)\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "  FILE          open an audio file on startup\n"
               "\n"
               "Record a short clip with the microphone, stop it with the same\n"
               "toggle, then play it with the Play button. File > Open loads a\n"
               "WAV, MP3 or FLAC file through miniaudio.\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  auto theme = std::string { };
  auto file = std::string { };

  for (auto i = 1; i < argc; ++i) {
    auto const arg = std::string_view { argv[i] };
    if (arg == "text" or arg == "sixel") {
      type = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else if (arg == "--help" or arg == "-h") {
      usage(argv[0]);
      return 0;
    } else if (arg == "--theme" and i + 1 < argc) {
      theme = argv[++i];
    } else if (arg.starts_with("--theme=")) {
      theme = arg.substr(8);
    } else if (not arg.starts_with("-") and file.empty()) {
      file = arg;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[tui++audio] event logging enabled (backend: " << type << ')');
  }

  if (not theme.empty() and not std::filesystem::exists(theme)) {
    std::fprintf(stderr, "theme '%s' not found; using the built-in theme\n", theme.c_str());
    theme.clear();
  }

  terminal.set_type(type);
  screen.get_look_and_feel()->load_theme(theme);

  auto app = app::AudioApp::build(type);
  if (not file.empty()) {
    app->open_file(file);
  }

  for (;;) {
    terminal.run_event_loop();
    if (auto next = app->take_backend_request()) {
      type = std::move(*next);
      terminal.set_type(type);
      screen.get_look_and_feel()->load_theme(theme);
      app->set_backend(type);
      laf::update_ui_tree(*app->get_frame());
      laf::reattach_frame(app->get_frame());
      continue;
    }
    break;
  }
  app.reset();
  return 0;
}
