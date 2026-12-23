// tui++demo - one browser for every component of tui++.
//
// A horizontal SplitPane holds a tree of components on the left and the demo
// of the selected component on the right. The menu bar follows the selection:
// the page contributes its own menus, while File (Open/Exit), Look and Feel,
// Theme and Language stay on every page.
//
//   tui++demo [--log-events] [--record FILE] [text|sixel]
//             [--theme NAME] [--page ID]
//
// A page that reads a file offers File > Open, which lists the extensions it
// accepts and hands the chosen path to the page. The video page needs
// TUI_ENABLE_VIDEO; the microphone and sound pages need TUI_ENABLE_AUDIO.

#include "DemoApp.h"
#include "ThemeFiles.h"
#include "Translations.h"

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#if defined(TUI_DEMO_EFFECTS)
#include <tui++/effects/EffectManager.h>
#include <tui++/effects/Plugins.h>
#endif

#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

using namespace tui;

namespace {

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [--record FILE] [text|sixel] [--theme NAME] [--page ID]\n"
               "\n"
               "  text          cell-based escape-sequence terminal (default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --theme NAME  a .tui file in .tui/laf/<backend> (default: built-in)\n"
               "  --page ID     open a page directly (e.g. table, text-area, text-style)\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "  --record FILE record the terminal output to FILE\n"
               "\n"
               "The tree on the left lists the components; the selected page and its\n"
               "menus fill the right side. File > Open loads the file a page accepts.\n",
               program);
  return 1;
}

std::ofstream &open_record_file(std::string const &path) {
  static auto file = std::ofstream { };
  if (not file.is_open()) {
    file.open(path, std::ios::binary | std::ios::trunc);
  }
  return file;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  auto theme = std::string { };
  auto page = std::string { };
  auto record_path = std::string { };

  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "text" or arg == "sixel") {
      type = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else if (arg == "--theme" and i + 1 < argc) {
      theme = argv[++i];
    } else if (arg.starts_with("--theme=")) {
      theme = arg.substr(8);
    } else if (arg == "--page" and i + 1 < argc) {
      page = argv[++i];
    } else if (arg.starts_with("--page=")) {
      page = arg.substr(7);
    } else if (arg == "--record" and i + 1 < argc) {
      record_path = argv[++i];
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << type << ')');
  }

  if (not record_path.empty()) {
    auto &record = open_record_file(record_path);
    if (not record) {
      std::fprintf(stderr, "cannot open the record file %s\n", record_path.c_str());
      return 1;
    }
    terminal.record_to(&record);
    log_event_ln("[demo] recording the terminal output to " << record_path);
  }

  demo::install_translations();

#if defined(TUI_DEMO_EFFECTS)
  effects::EffectManager::single->add_plugin(effects::create_fade_plugin());
  effects::EffectManager::single->add_plugin(effects::create_cross_fade_plugin());
  for (auto const &plugin : effects::create_text_effect_plugins()) {
    effects::EffectManager::single->add_plugin(plugin);
  }
#endif

  auto load_theme = [&theme](std::string const &backend) {
    auto path = theme.empty() ? std::string { } : demo::theme_path(theme, backend);
    if (not theme.empty() and path.empty()) {
      std::fprintf(stderr, "theme '%s' not found for the %s backend\n", theme.c_str(), backend.c_str());
    }
    screen.get_look_and_feel()->load_theme(path);
  };

  terminal.set_type(type);
  load_theme(type);

  auto app = demo::DemoApp::build(type, theme);
  if (not page.empty() and not app->show_page(page)) {
    std::fprintf(stderr, "unknown page '%s'\n", page.c_str());
    return usage(argv[0]);
  }

  for (;;) {
    terminal.run_event_loop();

    if (auto next = app->take_backend_request()) {
      app->prepare_backend_switch();
      type = std::move(*next);
      terminal.set_type(type);
      load_theme(type);
      app->set_backend(type);
      laf::update_ui_tree(*app->get_frame());
      app->refresh_theme_overrides();
      laf::reattach_frame(app->get_frame());
      continue;
    }

    if (auto next = app->take_theme_request()) {
      theme = std::move(*next);
      load_theme(type);
      app->apply_theme(theme);
      laf::update_ui_tree(*app->get_frame());
      app->refresh_theme_overrides();
      laf::reattach_frame(app->get_frame());
      continue;
    }

    break;
  }
}
