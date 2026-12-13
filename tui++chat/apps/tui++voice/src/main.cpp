// tui++voice - a 1:1 LAN voice call: UDP datagrams carrying Opus frames
// between two instances. There is no signaling server, no encryption and no
// NAT traversal; the two peers address each other directly on a trusted LAN.
//
//   tui++voice [text|sixel] [--theme FILE] [--log-events]
//              [--peer HOST:PORT] [--port N]

#include "VoiceApp.h"

#include <tui++/Screen.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <charconv>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

using namespace tui;

namespace {

int usage(char const *program) {
  std::fprintf(
      stderr,
      "usage: %s [text|sixel] [--theme FILE] [--log-events]\n"
      "          [--peer HOST:PORT] [--port N]\n"
      "\n"
      "  text             cell-based escape-sequence terminal (default)\n"
      "  sixel            pixel-based sixel terminal\n"
      "  --theme FILE     a .tui theme file (default: built-in)\n"
      "  --log-events     write the event/resize history to stderr\n"
      "  --peer HOST:PORT the other instance (its IP and UDP port)\n"
      "  --port N         bind this local UDP port (0 picks one, default)\n"
      "\n"
      "Run two instances, each with the other's address and port. Start a\n"
      "call with Call or Enter in the peer field; the status line shows the\n"
      "bound local port. Plain UDP is for a trusted LAN only.\n",
      program);
  return 1;
}

bool parse_port(std::string_view text, std::uint16_t &port) {
  auto value = std::uint32_t {0};
  auto const result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec != std::errc {} or
      result.ptr != text.data() + text.size() or value > 65535) {
    return false;
  }
  port = std::uint16_t(value);
  return true;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string {"text"};
  auto theme = std::string {};
  auto peer = std::string {};
  auto local_port = std::uint16_t {0};

  for (auto i = 1; i < argc; ++i) {
    auto const arg = std::string_view {argv[i]};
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
    } else if (arg == "--peer" and i + 1 < argc) {
      peer = argv[++i];
    } else if (arg.starts_with("--peer=")) {
      peer = arg.substr(7);
    } else if (arg == "--port" and i + 1 < argc) {
      if (not parse_port(argv[++i], local_port)) {
        return usage(argv[0]);
      }
    } else if (arg.starts_with("--port=")) {
      if (not parse_port(arg.substr(7), local_port)) {
        return usage(argv[0]);
      }
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[tui++voice] event logging enabled (backend: " << type << ')');
  }

  if (not theme.empty() and not std::filesystem::exists(theme)) {
    std::fprintf(stderr, "theme '%s' not found; using the built-in theme\n",
                 theme.c_str());
    theme.clear();
  }

  terminal.set_type(type);
  screen.get_look_and_feel()->load_theme(theme);

  auto app = app::VoiceApp::build();
  if (not peer.empty()) {
    app->set_peer_text(peer);
  }
  app->set_local_port(local_port);

  terminal.run_event_loop();
  app.reset();
  return 0;
}
