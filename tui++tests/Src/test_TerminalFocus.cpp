// Tests of the terminal focus report: the ESC[I / ESC[O decoding, the screen
// and window state it updates, the window-level event, and the reset sequence
// the abnormal-exit paths emit.

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/event/TerminalFocusEvent.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

}

void test_TerminalFocus() {
  std::fprintf(stderr, "test_TerminalFocus: ESC[I/ESC[O decoding, state and the window event\n");

  CHECK(Terminal::decode_terminal_focus_sequence('I') == true);
  CHECK(Terminal::decode_terminal_focus_sequence('O') == false);
  CHECK(not Terminal::decode_terminal_focus_sequence('A'));
  CHECK(not Terminal::decode_terminal_focus_sequence('~'));

  // The restore sequence the signal handlers and deinit send turns the report
  // off again.
  CHECK(Terminal::RESTORE_SEQUENCE.find("\x1b[?1004l") != std::string_view::npos);

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  frame->set_visible(true);
  frame->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();

  CHECK(screen.is_terminal_focused());
  CHECK(frame->is_terminal_focused());

  // A captured pointer is dropped when the terminal loses focus: the mouse-up
  // may land outside the terminal and never arrive.
  screen.set_mouse_capture(frame);
  CHECK(screen.get_mouse_capture() == frame);

  // Losing the terminal focus flips the state and posts the window-level event.
  terminal.new_terminal_focus_event(false);
  CHECK(not screen.is_terminal_focused());
  CHECK(screen.get_mouse_capture() == nullptr);
  CHECK(not frame->is_terminal_focused());
  auto event = screen.get_event_queue().pop(std::chrono::milliseconds::zero());
  CHECK(event != nullptr);
  auto focus_event = std::dynamic_pointer_cast<TerminalFocusEvent>(event);
  CHECK(focus_event != nullptr);
  CHECK(not focus_event->focused);
  CHECK(focus_event->source == frame);

  // A repeated report is the same state: no second event.
  terminal.new_terminal_focus_event(false);
  CHECK(screen.get_event_queue().pop(std::chrono::milliseconds::zero()) == nullptr);

  // Gaining it back flips the state and posts the focused event.
  terminal.new_terminal_focus_event(true);
  CHECK(screen.is_terminal_focused());
  CHECK(frame->is_terminal_focused());
  event = screen.get_event_queue().pop(std::chrono::milliseconds::zero());
  CHECK(event != nullptr);
  focus_event = std::dynamic_pointer_cast<TerminalFocusEvent>(event);
  CHECK(focus_event != nullptr);
  CHECK(focus_event->focused);

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_TerminalFocus: ok\n");
}
