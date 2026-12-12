// FileChooser demo for tui++: the modal chooser over the real filesystem.
//
//     FileChooserDemo              text screen  (cell-based escape sequences)
//     FileChooserDemo text         same as the default
//     FileChooserDemo sixel        sixel screen (pixel-based graphics)
//     FileChooserDemo --log-events ... with the event log on
//
// "Open file..." opens the list or table view of the chooser; "Choose folder..."
// opens it in directories-only mode. The two check boxes select the table view
// and an extension filter, and the result field shows the picked path (a
// read-only field, so the path can be selected and copied). The path field at
// the top of the dialog completes the paths of the real directory tree:
// a unique match fills it, several list their candidates.

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/FileChooser.h>
#include <tui++/FlowLayout.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>

#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace tui;

namespace {

namespace fs = std::filesystem;

// A small block of static text: one line per entry, painted at the line
// height. The block sizes itself to the widest line and the line count.
class TextBlock: public Panel {
  std::vector<std::string> lines;

  void measure() {
    auto metrics = screen.get_text_metrics();
    auto width = 0;
    for (auto const &line : this->lines) {
      width = std::max(width, metrics->get_width(line));
    }
    set_preferred_size(Dimension { width, int(this->lines.size()) * metrics->get_line_height() });
  }

public:
  explicit TextBlock(std::vector<std::string> lines) :
      lines(std::move(lines)) {
    measure();
  }

  void paint(Graphics &g) override {
    auto metrics = screen.get_text_metrics();
    for (auto i = std::size_t { 0 }; i < this->lines.size(); ++i) {
      g.draw_string(this->lines[i], 0, int(i) * metrics->get_line_height());
    }
  }
};

struct State {
  FileChooser::Mode mode = FileChooser::Mode::LIST;
  bool only_text = false;
  fs::path directory = fs::current_path();
};

fs::path home_directory() {
  if (auto const *home = std::getenv("HOME"); home and *home) {
    return home;
  }
  if (auto const *profile = std::getenv("USERPROFILE"); profile and *profile) {
    return profile;
  }
  return fs::current_path();
}

std::shared_ptr<Panel> make_row(int gap = 2) {
  auto row = make_component<Panel>();
  row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, gap, 0));
  return row;
}

std::shared_ptr<Frame> build_demo() {
  auto frame = make_component<Frame>();
  frame->add_listener([](WindowEvent &e) {
    if (e.id == WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  frame->set_size(screen.get_size());
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto intro = make_component<TextBlock>(std::vector<std::string> {
      "FileChooser demo",
      "The dialog reads the real filesystem: type in its path field to complete a",
      "path, pick a directory, or select a file and press OK.",
  });

  auto controls = make_component<Panel>();
  controls->set_layout(std::make_shared<BoxLayout>(controls.get(), BoxLayout::Y));

  auto state = std::make_shared<State>();
  auto actions = make_row();
  auto open_file = make_component<Button>("Open file...");
  auto open_folder = make_component<Button>("Choose folder...");
  auto quit = make_component<Button>("Quit");
  actions->add(open_file);
  actions->add(open_folder);
  actions->add(quit);

  auto options_row = make_row();
  auto table_view = make_component<CheckBox>("Table view");
  auto text_only = make_component<CheckBox>("Only .txt and .md");
  options_row->add(table_view);
  options_row->add(text_only);

  auto result_row = make_row(1);
  auto result_label = make_component<TextBlock>(std::vector<std::string> { "Last choice:" });
  auto result = make_component<TextField>("No file picked yet.", 48);
  result->set_editable(false);
  result_row->add(result_label);
  result_row->add(result);

  controls->add(intro);
  controls->add(actions);
  controls->add(options_row);
  controls->add(result_row);
  content->add(controls, BorderLayout::NORTH);

  // A button's listener is owned by the frame's tree, so the modal show call
  // holds the frame only weakly; the result field has no path back to the
  // buttons.
  auto weak_frame = std::weak_ptr<Frame> { frame };
  auto choose = [weak_frame, result, state](bool folders) {
    auto frame = weak_frame.lock();
    if (not frame) {
      return;
    }
    auto options = FileChooser::Options { };
    options.mode = state->mode;
    options.directories_only = folders;
    if (state->only_text and not folders) {
      options.extensions = { "txt", "md" };
    }
    options.recent = { state->directory };
    options.favourites = { home_directory() };
    auto picked = FileChooser::show_dialog(frame, folders ? "Choose folder" : "Open file", state->directory, options);
    if (not picked) {
      result->set_text("Cancelled.");
      return;
    }
    result->set_text(picked->string());
    auto error = std::error_code { };
    auto directory = fs::is_directory(*picked, error) ? *picked : picked->parent_path();
    if (not directory.empty()) {
      state->directory = directory;
    }
  };
  open_file->add_listener([choose](ActionEvent &) {
    choose(false);
  });
  open_folder->add_listener([choose](ActionEvent &) {
    choose(true);
  });
  quit->add_listener([](ActionEvent &) {
    terminal.shutdown();
  });

  table_view->add_listener([state, table_view = table_view.get()](ActionEvent &) {
    state->mode = table_view->is_selected() ? FileChooser::Mode::TABLE : FileChooser::Mode::LIST;
  });
  text_only->add_listener([state, text_only = text_only.get()](ActionEvent &) {
    state->only_text = text_only->is_selected();
  });

  frame->set_visible(true);
  open_file->request_focus(FocusEvent::Cause::ACTIVATION);
  return frame;
}

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "FileChooser demo for tui++. Opens a modal FileChooser over the real\n"
               "filesystem in list or table mode, for a file or a directory:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write the ordered event history to stderr\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "text" or arg == "sixel") {
      type.assign(arg);
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << type << ')');
  }

  terminal.set_type(type);
  auto frame = build_demo();
  terminal.set_title("tui++ FileChooser demo - " + type);
  terminal.run_event_loop();
}
