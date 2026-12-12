// StatusBar demo for tui++: the three text slots and the transient message.
//
//     StatusBarDemo              text screen  (cell-based escape sequences)
//     StatusBarDemo text         same as the default
//     StatusBarDemo sixel        sixel screen (pixel-based graphics)
//     StatusBarDemo --log-events ... with the event log on
//
// The bar at the bottom shows a start slot that follows the text field live, a
// steady center text and an end slot toggled by the check box. The buttons post
// info, warning, error and sticky messages: a message replaces the center slot
// in its severity color, and the bar's own timer clears it after three seconds
// (the sticky one waits for Clear). Once it clears, the persistent center text
// comes back.

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/FlowLayout.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/StatusBar.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>

#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tui;

namespace {

// A small block of static text: one line per entry, painted at the line
// height.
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
      "StatusBar demo",
      "The start slot follows the field; the buttons post a message over the center",
      "slot. The bar's timer clears a message after three seconds; Clear removes it",
      "at once and the persistent center text returns.",
  });

  auto bar = make_component<StatusBar>();
  bar->set_text(StatusBar::Slot::START, "StatusBar demo");
  bar->set_text(StatusBar::Slot::CENTER, "center: steady");
  bar->set_text(StatusBar::Slot::END, "ready");

  auto controls = make_component<Panel>();
  controls->set_layout(std::make_shared<BoxLayout>(controls.get(), BoxLayout::Y));

  auto start_row = make_row(1);
  auto start_label = make_component<TextBlock>(std::vector<std::string> { "Start slot:" });
  auto start_field = make_component<TextField>("StatusBar demo", 24);
  start_row->add(start_label);
  start_row->add(start_field);

  auto end_row = make_row();
  auto end_toggle = make_component<CheckBox>("Show end slot");
  end_toggle->set_selected(true);
  end_row->add(end_toggle);

  auto message_row = make_row();
  auto info = make_component<Button>("Info 3s");
  auto warn = make_component<Button>("Warning 3s");
  auto error = make_component<Button>("Error 3s");
  auto sticky = make_component<Button>("Sticky info");
  auto clear = make_component<Button>("Clear");
  message_row->add(info);
  message_row->add(warn);
  message_row->add(error);
  message_row->add(sticky);
  message_row->add(clear);

  auto quit_row = make_row();
  auto quit = make_component<Button>("Quit");
  quit_row->add(quit);

  controls->add(intro);
  controls->add(start_row);
  controls->add(end_row);
  controls->add(message_row);
  controls->add(quit_row);

  content->add(controls, BorderLayout::NORTH);
  content->add(bar, BorderLayout::SOUTH);

  // The buttons live in the frame's tree; they hold the bar and the field
  // weakly, so a listener never keeps a sibling alive.
  auto weak_bar = std::weak_ptr<StatusBar> { bar };
  start_field->add_listener([weak_bar, start_field = start_field.get()](ChangeEvent &) {
    if (auto bar = weak_bar.lock()) {
      bar->set_text(StatusBar::Slot::START, start_field->get_text());
    }
  });
  end_toggle->add_listener([weak_bar, end_toggle = end_toggle.get()](ActionEvent &) {
    if (auto bar = weak_bar.lock()) {
      bar->set_text(StatusBar::Slot::END, end_toggle->is_selected() ? "ready" : "");
    }
  });

  auto post = [weak_bar](std::string text, StatusBar::Severity severity,
                         std::chrono::milliseconds timeout = StatusBar::DEFAULT_MESSAGE_TIMEOUT) {
    if (auto bar = weak_bar.lock()) {
      bar->set_message(text, severity, timeout);
    }
  };
  info->add_listener([post](ActionEvent &) {
    post("Saved: all changes are synced.", StatusBar::Severity::INFO);
  });
  warn->add_listener([post](ActionEvent &) {
    post("Warning: the scratch space is almost full.", StatusBar::Severity::WARN);
  });
  error->add_listener([post](ActionEvent &) {
    post("Error: the device did not respond.", StatusBar::Severity::ERROR);
  });
  sticky->add_listener([post](ActionEvent &) {
    post("Sticky info: press Clear when you are done.", StatusBar::Severity::INFO, std::chrono::milliseconds::zero());
  });
  clear->add_listener([weak_bar](ActionEvent &) {
    if (auto bar = weak_bar.lock()) {
      bar->clear_message();
    }
  });
  quit->add_listener([](ActionEvent &) {
    terminal.shutdown();
  });

  frame->set_visible(true);
  start_field->request_focus(FocusEvent::Cause::ACTIVATION);
  return frame;
}

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "StatusBar demo for tui++. Shows the start/center/end slots and the\n"
               "transient info/warning/error messages with the bar's own timeout:\n"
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
  terminal.set_title("tui++ StatusBar demo - " + type);
  terminal.run_event_loop();
}
