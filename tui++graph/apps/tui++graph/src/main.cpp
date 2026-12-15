// tui++graph - draws a DOT graph as boxes and orthogonal edges on the text or
// sixel backend. Shortened node and edge labels expand in place on hover.
//
//   tui++graph [text|sixel] [--theme FILE] [--log-events]
//              [--flow down|right] [--color source|target|none]
//              [--node-label-width N] [--edge-label-width N]
//              [--rounded] [--rounded-nodes] [--rounded-edges] [FILE]

#include "GraphApp.h"

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/graph/DotLoader.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>

using namespace tui;

namespace {

constexpr auto SAMPLE_GRAPH = std::string_view { R"(digraph packages {
  regexp [label="regexp"]
  bytes [label="bytes"]
  sort [label="sort"]
  strconv [label="strconv"]
  strings [label="strings"]
  math [label="math"]
  io [label="io"]
  unicode [label="unicode"]
  "internal/bytealg" [label="internal/bytealg"]
  "math/bits" [label="math/bits"]
  errors [label="errors - a deliberately long node label for hover expansion"]
  sync [label="sync"]
  "internal/cpu" [label="internal/cpu"]
  "internal/reflectlite" [label="internal/reflectlite - another long package label"]
  "internal/race" [label="internal/race"]
  "sync/atomic" [label="sync/atomic"]
  unsafe [label="unsafe"]
  runtime [label="runtime - long label to demonstrate in-place hover expansion"]
  regexp -> bytes [label="compile expressions into bytecode"]
  regexp -> strconv
  regexp -> strings
  bytes -> sort
  bytes -> strconv
  strconv -> math
  strconv -> strings
  strings -> unicode [label="runes and utf8"]
  "internal/bytealg" -> errors
  "internal/bytealg" -> regexp
  math -> "math/bits"
  math -> errors
  io -> errors
  io -> "internal/cpu"
  errors -> sync
  sync -> "sync/atomic"
  "internal/reflectlite" -> errors
  "internal/reflectlite" -> unsafe
  "internal/race" -> runtime
  runtime -> unsafe
  "internal/cpu" -> runtime
  unicode -> "internal/cpu"
}
)" };

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [text|sixel] [--theme FILE] [--log-events]\n"
               "          [--flow down|right] [--color source|target|none]\n"
               "          [--node-label-width N] [--edge-label-width N]\n"
               "          [--rounded] [--rounded-nodes] [--rounded-edges] [FILE]\n"
               "\n"
               "  text                 cell-based escape-sequence terminal (default)\n"
               "  sixel                pixel-based sixel terminal\n"
               "  --theme FILE         a .tui theme file (default: built-in)\n"
               "  --log-events         write the event/resize history to stderr\n"
               "  --flow DIR           layer direction: down (default) or right\n"
               "  --color MODE         edge color: source (default), target or none\n"
               "  --node-label-width N shorten node labels to N cells (0 = off)\n"
               "  --edge-label-width N shorten edge labels to N cells (0 = off)\n"
               "  --rounded            round nodes and edge corners\n"
               "  --rounded-nodes      round node boxes only\n"
               "  --rounded-edges      round edge turns only\n"
               "  FILE                 a Graphviz DOT file; '-' reads stdin and\n"
               "                       omitted draws the built-in sample\n",
               program);
  return 1;
}

bool parse_width(std::string_view text, int &value) {
  auto parsed = 0;
  auto const result = std::from_chars(text.data(), text.data() + text.size(), parsed);
  if (result.ec != std::errc { } or result.ptr != text.data() + text.size() or parsed < 0) {
    return false;
  }
  value = parsed;
  return true;
}

}

int main(int argc, char *argv[]) {
  auto type = std::string { "text" };
  auto theme = std::string { };
  auto file = std::string { };
  auto trace = false;
  auto force_rounded = false;
  auto options = graph::LayoutOptions { };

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
    } else if (arg == "--flow" and i + 1 < argc) {
      auto const value = std::string_view { argv[++i] };
      if (value == "right") {
        options.flow = graph::FlowDirection::RIGHT;
      } else if (value == "down") {
        options.flow = graph::FlowDirection::DOWN;
      } else {
        return usage(argv[0]);
      }
    } else if (arg == "--color" and i + 1 < argc) {
      auto const value = std::string_view { argv[++i] };
      if (value == "source") {
        options.edge_color = graph::EdgeColorMode::SOURCE;
      } else if (value == "target") {
        options.edge_color = graph::EdgeColorMode::TARGET;
      } else if (value == "none") {
        options.edge_color = graph::EdgeColorMode::NONE;
      } else {
        return usage(argv[0]);
      }
    } else if (arg == "--node-label-width" and i + 1 < argc) {
      if (not parse_width(argv[++i], options.max_node_label_width)) {
        return usage(argv[0]);
      }
    } else if (arg == "--edge-label-width" and i + 1 < argc) {
      if (not parse_width(argv[++i], options.max_edge_label_width)) {
        return usage(argv[0]);
      }
    } else if (arg == "--rounded") {
      options.rounded_nodes = true;
      options.rounded_edges = true;
      force_rounded = true;
    } else if (arg == "--rounded-nodes") {
      options.rounded_nodes = true;
      force_rounded = true;
    } else if (arg == "--rounded-edges") {
      options.rounded_edges = true;
    } else if (arg.starts_with("-") and arg != "-") {
      return usage(argv[0]);
    } else {
      file = arg;
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[tui++graph] event logging enabled (backend: " << type << ')');
  }

  if (not theme.empty() and not std::filesystem::exists(theme)) {
    std::fprintf(stderr, "theme '%s' not found; using the built-in theme\n", theme.c_str());
    theme.clear();
  }

  auto text = std::string { };
  if (file.empty()) {
    text = std::string(SAMPLE_GRAPH);
  } else if (file == "-") {
    text = std::string(std::istreambuf_iterator<char> { std::cin }, std::istreambuf_iterator<char> { });
  } else {
    auto input = std::ifstream { file, std::ios::binary };
    if (not input) {
      std::fprintf(stderr, "cannot open '%s'\n", file.c_str());
      return 1;
    }
    text = std::string(std::istreambuf_iterator<char> { input }, std::istreambuf_iterator<char> { });
  }

  auto loaded = graph::parse_dot(text);
  if (not loaded.ok()) {
    std::fprintf(stderr, "DOT parse error: %s\n", loaded.error.c_str());
    return 1;
  }
  if (force_rounded) {
    for (auto &node : loaded.graph.get_nodes()) {
      node.shape = std::nullopt;
    }
  }

  auto load_theme = [&theme] {
    screen.get_look_and_feel()->load_theme(theme);
  };

  terminal.set_type(type);
  load_theme();

  auto app = app::GraphApp::build(std::move(loaded.graph), options, type);
  for (;;) {
    terminal.run_event_loop();
    if (auto next = app->take_backend_request()) {
      type = std::move(*next);
      terminal.set_type(type);
      load_theme();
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
