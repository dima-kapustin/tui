// tui++themes - a WYSIWYG editor for the text and sixel theme files.
//
// The theme file's block/property tree is the left column: the Global group
// lists the file's declarations, and the component blocks follow by name. The
// value editors are the middle column; the third column merges each
// component's rows into one cell and paints a live sample of that component,
// centered in it. An edit refreshes the sample column; Theme > Apply Edited
// Theme installs the document as the editor's own theme.
//
//   tui++themes [--log-events] [text|sixel] [theme-name]
//
// A block row's value cell shows its named base, or `: LineBorder` for a
// border without one; a blank value cell means none. A declaration shows
// `: Font`/`: Color`. Double-click/F2 opens the editor for the cell, Enter
// commits, Escape cancels. A color cell opens the color chooser, or a list
// of the file's declared colors when it has any; the first item opens the
// chooser. File > Open lists the themes of both backends; Save writes only
// the edited lines. Theme switches the terminal backend live and applies the
// edited document to the editor.
//
// Hovering a row draws its actions at the right of the Object column: '+' adds
// a property, 'R' renames a declaration, '-' removes the declaration, reverts
// the property or removes an inline border/shadow/insets. Double-click/F2 on a
// declaration's name edits the name in place and rewrites its references. A
// color declaration listed in the Global group renames the same way.
//
// The theme files sit at .tui/laf/<backend>/<name>.tui above the working
// directory; the editor finds the nearest one the way the other demos do.
// Without a theme name the "light" theme opens. File > Reload discards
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
               "  theme-name    a .tui file in .tui/laf/<backend> (default: light)\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "\n"
               "The Object column is the file's tree: the Global group lists its\n"
               "declarations, and the component blocks follow by name. Value edits a\n"
               "row, and Preview merges a component's rows and paints its live sample\n"
               "in them. Hover a row for its actions: '+' adds a property, 'R' renames a\n"
               "declaration, '-' removes it or reverts the property. A block's value cell\n"
               "shows its ': Name' suffix, or ': LineBorder' for a border without one; a\n"
               "blank cell means no inheritance. Double-click/F2 edits a value, or the name\n"
               "of a declaration. A color cell opens the chooser, or the file's declared\n"
               "colors it may name. File > Open, Save and Reload; Theme > Apply Edited\n"
               "Theme installs the document, and Text/Sixel switch the backend; Ctrl+C or\n"
               "File > Exit quits.\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  auto theme = std::string { "light" };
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
