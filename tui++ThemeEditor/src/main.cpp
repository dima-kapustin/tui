// tui++ Theme Editor - a WYSIWYG editor for text and sixel theme files.
//
// The theme file's block/property tree is the left column; the value editors
// are the middle column; the third column merges each component's rows into
// one cell and paints a live sample of that component, centered in it. A
// commit re-reads the document as the current theme and repaints the editor
// and every sample.
//
//   ThemeEditor [--log-events] [text|sixel] [theme-name]
//
// A block row's value cell shows `: Name` for its inheritance suffix (or
// `: (none)`); a declaration shows `: Font`/`: Color`. Double-click/F2 opens
// the editor for the cell, Enter commits, Escape cancels. A color cell opens
// the color chooser, or a list of the file's declared colors when it has any;
// the first item opens the chooser. File > Open lists the themes of
// both backends; Save writes only the edited lines. Look and Feel switches the
// terminal backend live.
//
// The theme files sit at .tui/laf/<backend>/<name>.tui above the working
// directory; the editor finds the nearest one the way the other demos do.
// Without a theme name the "default" theme opens. File > Reload discards
// unsaved edits; the status line marks an unsaved document with '*'.

#include "ThemeEditor.h"

#include <tui++/Frame.h>
#include <tui++/Screen.h>

#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

using namespace tui;

namespace {

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text|sixel] [theme-name]\n"
               "\n"
               "  text          cell-based escape-sequence terminal (default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  theme-name    a .tui file in .tui/laf/<backend> (default: default)\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "\n"
               "The Object column is the theme file tree, Value edits it, and Preview\n"
               "merges a component's rows and paints its live sample in them. A block's\n"
               "value cell shows its ': Name' suffix; ': (none)' adds no inheritance.\n"
               "Double-click/F2 edits a value; a color cell opens the chooser, or the\n"
               "file's declared colors it may name. File > Open, Save and Reload; Look\n"
               "and Feel switches the backend; Ctrl+C or File > Exit quits.\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  auto theme = std::string { "default" };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      type = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else if (arg.starts_with("--theme=")) {
      theme = arg.substr(8);
    } else if (arg == "--theme" and i + 1 < argc) {
      theme = argv[++i];
    } else if (not arg.starts_with('-')) {
      theme = arg;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[theme editor] event logging enabled (backend: " << type << ')');
  }

  terminal.set_type(type);
  auto requested_backend = std::make_shared<std::string>();
  auto app = editor::ThemeEditor::build(type, requested_backend, theme);

  for (;;) {
    terminal.set_title("tui++ Theme Editor - " + (theme.empty() ? std::string("built-in") : theme));
    terminal.run_event_loop();
    if (requested_backend->empty()) {
      break;
    }
    type = *requested_backend;
    requested_backend->clear();
    terminal.set_type(type);
    app->set_backend(type);
    laf::update_ui_tree(*app->get_frame());
    laf::reattach_frame(app->get_frame());
  }
}
