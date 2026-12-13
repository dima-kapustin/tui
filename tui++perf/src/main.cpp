// Benchmarks the text screen's emission path (TextScreen::print_rows_region
// + terminal flush) by counting what actually reaches the terminal: bytes
// written, flush (sync) calls, and CPU time. The console output is replaced
// by a counting sink, so the numbers below are the exact byte stream and
// flush count the terminal would receive -- the two quantities that decide
// how much of the per-repaint latency (tens of ms per ConPTY flush in the
// demo logs) is unavoidable.
//
// Results go to stderr; stdout carries the terminal's own escape stream
// (separate the two when redirecting).
//
// Scenarios mirror the menu-bar page interactions:
//   S1  first full paint of the frame (show)
//   S2  full refresh with NOTHING changed           (dup emission?)
//   S3  region repaint of the status panel, unchanged content
//   S4  pointer moved, damage covers the whole panel
//   S5  pointer moved, damage covers only the changed digits
//   S6  popup menu opens   (show_window -> refresh)
//   S7  popup menu closes  (hide_window -> refresh)
//   S8  menu rollover (arm highlight toggle)
//   S9  two UNCHANGED damaged regions in one pass
//   S10 menu and pointer both changed, one pass     (flush count)
//   S11 full refresh after all the churn            (shadow consistency)
//
// S1/S6/S7 are single-shot (show/hide paint once); the rest are averaged
// over N iterations.
//
// `tui++perf --markdown` replaces the menu scenarios with the MarkdownView
// ones: M1 one-line scroll, M2 stop and re-pin with autoscroll on, M3 append
// while following, M4 one-line scroll inside a highlighted code fence. They
// answer the event/pin and token-span cost of the view, not the menu damage
// scenarios, so do not compare their bytes with S1-S11.
//
// `tui++perf --syntax` measures the TextArea's per-glyph token paint: T1 one-
// line scroll through a highlighted file, with the line-state cache warm.

#include <tui++/BorderLayout.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/MarkdownView.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextArea.h>
#include <tui++/TextBuffer.h>
#include <tui++/TextMetrics.h>
#include <tui++/syntax/Syntax.h>
#include <tui++/terminal/Terminal.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <iostream>
#include <memory>
#include <streambuf>
#include <string>
#include <string_view>
#include <utility>

using namespace tui;

namespace {

// Counts every byte and every flush (pubsync) the terminal layer writes.
struct CountingSink: std::streambuf {
  size_t bytes = 0;
  size_t syncs = 0;

  std::streamsize xsputn(const char *, std::streamsize n) override {
    this->bytes += size_t(n);
    return n;
  }

  int overflow(int c) override {
    if (c != EOF) {
      ++this->bytes;
    }
    return c;
  }

  int sync() override {
    ++this->syncs;
    return 0;
  }
};

struct Stat {
  double ms = 0;
  size_t bytes = 0;
  size_t syncs = 0;
};

// Runs `fn` once per iteration with the counting sink installed and returns
// the averaged statistics (bytes and syncs are constant across iterations
// when every iteration repaints; for single-shot scenarios pass 1).
Stat measure(int iterations, const std::function<void()> &fn) {
  CountingSink sink;
  auto old = std::cout.rdbuf(&sink);
  auto t0 = std::chrono::steady_clock::now();
  for (auto i = 0; i < iterations; ++i) {
    fn();
  }
  auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::cout.rdbuf(old);
  return { ms / iterations, sink.bytes / size_t(iterations), sink.syncs / size_t(iterations) };
}

void report(const char *name, const Stat &s) {
  std::fprintf(stderr, "%-46s %10zu B  %4zu flush  %8.3f ms\n", name, s.bytes, s.syncs, s.ms);
}

// Bottom status panel whose last line changes with the "pointer position",
// standing in for the demo's HoverPanel.
class StatusPanel: public Component {
  std::string pointer_text;

public:
  StatusPanel() {
    set_opaque(true);
    set_background_color(Color { 24, 26, 34 });
    set_foreground_color(Color { 200, 200, 205 });
  }

  void set_pointer(int x, int y) {
    this->pointer_text = "pointer=(x=" + std::to_string(x) + ", y=" + std::to_string(y) + ")";
  }

  void paint(Graphics &g) override {
    auto w = get_width();
    auto h = get_height();
    auto metrics = screen.get_text_metrics();
    auto line = metrics->get_line_height();

    g.set_background_color(Color { 24, 26, 34 });
    g.fill_rect(0, 0, w, h);
    g.set_foreground_color(Color { 200, 200, 205 });
    g.draw_string("hover: (none)", 1, 0);
    g.draw_string("bounds=(x=0, y=0, w=" + std::to_string(w) + ", h=" + std::to_string(h) + ")", 1, line);
    g.draw_string(this->pointer_text.empty() ? "pointer=(x=0, y=0)" : this->pointer_text, 1, 2 * line);
  }
};

} // namespace

int run_markdown_probe() {
  auto size = terminal.get_size();
  std::fprintf(stderr, "terminal size: %dx%d\n", size.width, size.height);

  auto frame = make_component<Frame>();
  frame->set_size(size);
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto view = make_component<MarkdownView>();
  pane->set_viewport_view(view);

  auto document = std::string { };
  document += "# Markdown probe\n\n";
  for (auto i = 0; i != 400; ++i) {
    document += "Paragraph " + std::to_string(i) + " with **bold**, `code` and [a link](https://example.com).\n\n";
  }
  view->set_markdown(std::move(document));
  frame->set_visible(true);
  screen.refresh();

  auto viewport = pane->get_viewport();
  auto visible = Rectangle { 0, 0, viewport->get_width(), viewport->get_height() };
  auto step = std::max(1, view->get_scrollable_unit_increment(visible, Orientation::VERTICAL));
  // The view repaints by posting invocations; drain them before the refresh so
  // the measured pass paints the state the scenario just set. empty()/pop()
  // avoids the condition-variable wait a zero timeout still pays.
  auto drain = [] {
    while (not screen.get_event_queue().empty()) {
      screen.get_event_queue().pop();
    }
  };

  // Warm up the lazy measure and the scroll window before the numbers.
  viewport->set_view_position(0, step * 10);
  drain();
  screen.repaint_damaged();
  viewport->set_view_position(0, step * 50);
  drain();
  screen.repaint_damaged();
  viewport->set_view_position(0, 0);
  drain();
  screen.repaint_damaged();

  constexpr auto N = 300;
  auto tick = 0;
  auto scroll = [&] {
    viewport->set_view_position(0, (tick & 1) ? 0 : step);
    ++tick;
    drain();
    screen.repaint_damaged();
  };
  report("M1 scroll one line, static document", measure(N, scroll));

  view->set_auto_scroll(true);
  drain();
  screen.repaint_damaged();
  auto end = std::max(0, viewport->get_view_size().height - viewport->get_height());
  auto pin = [&] {
    // One line up stops the follow; the explicit request pins it back. Both
    // positions are inside the materialized window, so this isolates the
    // policy/event cost from a full window render.
    viewport->set_view_position(0, std::max(0, end - step));
    view->set_auto_scroll(true);
    drain();
  };
  // No repaint here: the pin returns to the same end state, so the question is
  // the policy/event cost, not the emission of an unchanged viewport.
  report("M2 stop and re-pin, no repaint", measure(N, pin));
  screen.repaint_damaged();

  view->begin_markdown();
  drain();
  screen.repaint_damaged();
  for (auto i = 0; i != 20; ++i) {
    view->append_markdown("warm-up line\n\n");
  }
  drain();
  screen.repaint_damaged();
  constexpr auto APPENDS = 100;
  auto append_index = 0;
  auto append = [&] {
    view->append_markdown("streamed line " + std::to_string(append_index++) + "\n\n");
    drain();
    screen.repaint_damaged();
  };
  report("M3 append while following", measure(APPENDS, append));

  // M4: the token spans of a fenced block -- each code line paints one run per
  // token instead of one run per line. A fresh document leaves the streaming
  // state M3 set up, and the measured window sits inside the fence.
  auto code_document = std::string { "# Syntax probe\n\n```cpp\n" };
  for (auto i = 0; i != 120; ++i) {
    code_document += "int value" + std::to_string(i) + " = " + std::to_string(i) + "; // note\n";
  }
  code_document += "```\n";
  view->set_markdown(std::move(code_document));
  drain();
  screen.repaint_damaged();
  tick = 0;
  auto code_scroll = [&] {
    viewport->set_view_position(0, step * (20 + (tick & 1)));
    ++tick;
    drain();
    screen.repaint_damaged();
  };
  report("M4 scroll one line, highlighted code", measure(N, code_scroll));

  frame->set_visible(false);
  return 0;
}

int run_syntax_probe() {
  auto size = terminal.get_size();
  std::fprintf(stderr, "terminal size: %dx%d\n", size.width, size.height);

  auto frame = make_component<Frame>();
  frame->set_size(size);
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto area = make_component<TextArea>();
  auto buffer = TextBuffer::create_empty();
  auto text = std::string { };
  for (auto i = 0; i != 2000; ++i) {
    text += "int value" + std::to_string(i) + " = " + std::to_string(i) + "; // note\n";
  }
  buffer->replace(0, 0, text);
  buffer->scan_to_end();
  area->set_buffer(buffer);
  area->set_highlighter(syntax::find("cpp"));
  pane->set_viewport_view(area);
  frame->set_visible(true);
  screen.refresh();

  auto viewport = pane->get_viewport();
  auto visible = Rectangle { 0, 0, viewport->get_width(), viewport->get_height() };
  auto step = std::max(1, area->get_scrollable_unit_increment(visible, Orientation::VERTICAL));
  auto drain = [] {
    while (not screen.get_event_queue().empty()) {
      screen.get_event_queue().pop();
    }
  };
  // Warm the per-line state cache at the measured depth: the first scroll this
  // far lexes every preceding line once, and that fill is not the steady cost.
  viewport->set_view_position(0, step * 500);
  drain();
  screen.repaint_damaged();

  constexpr auto N = 300;
  auto tick = 0;
  auto scroll = [&] {
    viewport->set_view_position(0, step * (500 + (tick & 1)));
    ++tick;
    drain();
    screen.repaint_damaged();
  };
  report("T1 scroll one line, highlighted text area", measure(N, scroll));

  frame->set_visible(false);
  return 0;
}

int main(int argc, char *argv[]) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  terminal.set_type("text");

  if (argc > 1 and std::string_view(argv[1]) == "--markdown") {
    return run_markdown_probe();
  }

  if (argc > 1 and std::string_view(argv[1]) == "--syntax") {
    return run_syntax_probe();
  }

  auto size = terminal.get_size();
  std::fprintf(stderr, "terminal size: %dx%d\n", size.width, size.height);

  auto frame = make_component<Frame>();
  frame->set_size(size);
  // Not shown yet (Window::init makes it invisible): S1 measures the very
  // first set_visible(true).

  auto content = make_component<Panel>();
  content->set_background_color(Color { 0, 0, 128 });
  frame->add(content);

  auto status = make_component<StatusPanel>();
  auto cell = screen.get_text_metrics()->get_line_height();
  status->set_preferred_size(Dimension { 0, 3 * cell });
  status->set_pointer(1, 1);
  frame->add(status, BorderLayout::SOUTH);

  auto menu_bar = make_component<MenuBar>();
  auto file_menu = make_component<Menu>("File");
  auto item = make_component<MenuItem>("Open");
  file_menu->add(item);
  menu_bar->add(file_menu);
  frame->set_menu_bar(menu_bar);

  // Geometry of the interesting parts, filled in once layout has run (see
  // the warm-up below). Captured by reference by the scenario lambdas.
  Rectangle status_bounds { };
  Rectangle file_bounds { };
  Rectangle digits_span { };

  // Alternates between pointer texts of equal shape ("pointer=(x=40, y=1)"
  // vs "pointer=(x=41, y=2)"), so every iteration changes the same few
  // cells -- like a pointer crossing one cell.
  auto tick = 0;
  auto next_pointer = [&] {
    status->set_pointer(tick & 1 ? 41 : 40, (tick >> 1) & 1 ? 2 : 1);
    ++tick;
  };

  auto first_show = [&] {
    frame->set_visible(true);
  };
  auto full_refresh = [&] {
    screen.refresh();
  };
  auto damage_status = [&] {
    screen.add_damage(status_bounds);
    screen.repaint_damaged();
  };
  auto status_region = [&] {
    damage_status();
  };
  auto changed_pointer = [&] {
    next_pointer();
    damage_status();
  };
  auto changed_digits = [&] {
    next_pointer();
    screen.add_damage(digits_span);
    screen.repaint_damaged();
  };
  auto popup_open = [&] {
    file_menu->set_popup_menu_visible(true);
  };
  auto popup_close = [&] {
    file_menu->set_popup_menu_visible(false);
  };
  auto rollover = [&] {
    file_menu->set_armed((tick & 1) != 0);
    file_menu->repaint();
    screen.repaint_damaged();
  };
  auto two_regions = [&] {
    screen.add_damage(file_bounds);
    screen.add_damage(status_bounds);
    screen.repaint_damaged();
  };
  auto both_changed = [&] {
    file_menu->set_armed((tick & 1) != 0);
    file_menu->repaint();
    next_pointer();
    screen.add_damage(file_bounds);
    screen.add_damage(status_bounds);
    screen.repaint_damaged();
  };

  constexpr auto N = 300;

  report("S1 first Window::show (full paint)", measure(1, first_show));

  // Warm up: popup window creation, a few paints, final layout.
  popup_open();
  popup_close();
  full_refresh();
  status_region();
  changed_pointer();

  status_bounds = Rectangle { status->get_location_on_screen(), status->get_size() };
  file_bounds = Rectangle { file_menu->get_location_on_screen(), file_menu->get_size() };
  std::fprintf(stderr, "status panel: (%d, %d %dx%d), file menu: (%d, %d %dx%d)\n", //
              status_bounds.x, status_bounds.y, status_bounds.width, status_bounds.height, //
              file_bounds.x, file_bounds.y, file_bounds.width, file_bounds.height);

  // The pointer line is "pointer=(x=.., y=.)": its digits live in columns
  // 12..18 of the drawn text (screen x = status.x + 13 .. + 20).
  digits_span = Rectangle { status_bounds.x + 12, status_bounds.y + 2 * cell, 9, 1 };

  // Re-show so the measured S2..S9 all start from the same visible state.
  first_show();

  report("S2 full refresh, nothing changed", measure(N, full_refresh));
  report("S3 status region repaint, unchanged", measure(N, status_region));
  report("S4 pointer moved, panel-wide damage", measure(N, changed_pointer));
  report("S5 pointer moved, digits-only damage", measure(N, changed_digits));
  report("S6 popup open (show_window -> refresh)", measure(1, popup_open));
  report("S7 popup close (hide_window -> refresh)", measure(1, popup_close));
  report("S8 menu rollover (arm highlight)", measure(N, rollover));
  report("S9 two UNCHANGED regions, one pass", measure(N, two_regions));
  report("S10 menu + pointer changed, one pass", measure(N, both_changed));
  report("S11 full refresh after churn (shadow consistency)", measure(1, full_refresh));

  // Leave the popup in a known state and close the frame cleanly so the
  // terminal restore sequence runs while stdout is back on the console.
  file_menu->set_popup_menu_visible(false);
  frame->set_visible(false);
  return 0;
}
