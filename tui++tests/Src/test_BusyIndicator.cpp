// Tests of BusyIndicator: the preferred size, the owned timer's start/stop
// and frame cycle, label updates and the foreground the paint uses.
//
// The timer is driven through Screen::run_pending_timers after a short sleep,
// since the indicator deliberately has no public tick or advance hook.

#include <tui++/BorderLayout.h>
#include <tui++/BusyIndicator.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>

using namespace tui;

namespace {

void drain_events() {
  auto &queue = screen.get_event_queue();
  for (auto i = 0; i < 2000; ++i) {
    auto event = queue.pop(std::chrono::milliseconds(2));
    if (not event) {
      return;
    }
    if (event->id == InvocationEvent::INVOCATION) {
      static_cast<InvocationEvent&>(*event).dispatch();
    }
  }
  assert(not "event queue did not drain");
}

}

void test_BusyIndicator() {
  std::fprintf(stderr, "test_BusyIndicator: timer ownership, frame cycle, label and paint\n");

  auto &text = dynamic_cast<TextScreen &>(screen);
  text.set_color_depth(Terminal::ColorDepth::TRUECOLOR);

  auto metrics = screen.get_text_metrics();
  auto frames = std::array<std::string_view, 2> { "A", "B" };

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto indicator = make_component<BusyIndicator>("run", frames);
  indicator->set_foreground_color(Color { 10, 20, 30 });
  frame->get_content_pane()->add(indicator, BorderLayout::NORTH);
  frame->set_visible(true);
  drain_events();

  assert(indicator->get_preferred_size().height == metrics->get_line_height());
  assert(indicator->get_preferred_size().width == metrics->get_width("A") + metrics->get_char_width(' ') + metrics->get_width("run"));

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto paint = [&] {
    drain_events();
    text.clear();
    screen.refresh();
    auto bytes = capture.str();
    capture.str({ });
    return bytes;
  };

  auto first = paint();
  assert(first.find("A") != std::string::npos);
  assert(first.find("run") != std::string::npos);
  assert(first.find("\x1b[38;2;10;20;30m") != std::string::npos);

  indicator->set_frame_interval(std::chrono::milliseconds(1));
  indicator->set_running(true);
  assert(indicator->is_running());
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  screen.run_pending_timers();
  indicator->set_running(false);
  assert(not indicator->is_running());

  auto second = paint();
  assert(second.find("B") != std::string::npos);
  assert(second.find("run") != std::string::npos);
  assert(second.find("A") == std::string::npos);

  indicator->set_label("busy");
  auto third = paint();
  assert(third.find("B") != std::string::npos);
  assert(third.find("busy") != std::string::npos);

  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain_events();

  std::fprintf(stderr, "test_BusyIndicator: ok\n");
}
