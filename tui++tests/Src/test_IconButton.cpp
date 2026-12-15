// Tests of IconButton: its face/gap preferred size, the click and focused
// Enter/Space actions, and the paint rule that inverts only the face cells.
//
// A real Frame is shown on the text screen; the emitted stream is replayed on
// a small VT model that records each cell's glyph and background, so the gap
// beside a focused icon can be checked cell by cell.

#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/IconButton.h>
#include <tui++/Point.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace tui;

namespace {

struct VtModel {
  int rows;
  int cols;
  std::vector<std::vector<std::string>> cell;
  std::vector<std::vector<std::string>> background;
  int cursor_row = 0;
  int cursor_col = 0;
  std::string background_state = "-";

  explicit VtModel(int rows, int cols) :
      rows(rows), cols(cols),
      cell(std::size_t(rows), std::vector<std::string>(std::size_t(cols), " ")),
      background(std::size_t(rows), std::vector<std::string>(std::size_t(cols), "-")) {
  }

  void blank_row(int y) {
    std::fill(this->cell[std::size_t(y)].begin(), this->cell[std::size_t(y)].end(), " ");
    std::fill(this->background[std::size_t(y)].begin(), this->background[std::size_t(y)].end(), "-");
  }

  void set_sgr(std::vector<int> const &params) {
    auto i = std::size_t { 0 };
    while (i < params.size()) {
      auto code = params[i];
      if (code == 0) {
        this->background_state = "-";
      } else if (code == 49) {
        this->background_state = "-";
      } else if ((code == 38 or code == 48) and i + 4 < params.size() and params[i + 1] == 2) {
        if (code == 48) {
          this->background_state = std::to_string(params[i + 2]) + "," + std::to_string(params[i + 3]) + "," + std::to_string(params[i + 4]);
        }
        i += 5;
        continue;
      }
      ++i;
    }
  }

  void print(std::string const &glyph) {
    this->cell[std::size_t(this->cursor_row)][std::size_t(this->cursor_col)] = glyph;
    this->background[std::size_t(this->cursor_row)][std::size_t(this->cursor_col)] = this->background_state;
    if (++this->cursor_col >= this->cols) {
      this->cursor_col = 0;
    }
  }

  void move_cursor(int row, int col) { // 1-based parameters
    this->cursor_row = std::clamp(row - 1, 0, this->rows - 1);
    this->cursor_col = std::clamp(col - 1, 0, this->cols - 1);
  }

  bool apply(std::string const &stream) {
    enum class State { TEXT, ESC, CSI };
    auto state = State::TEXT;
    auto params = std::vector<int> { };
    auto param = 0;
    auto have_param = false;
    auto i = std::size_t { 0 };
    while (i < stream.size()) {
      auto c = static_cast<unsigned char>(stream[i]);
      switch (state) {
      case State::TEXT:
        if (c == 0x1B) {
          state = State::ESC;
          ++i;
        } else if (c >= 0x20) {
          auto len = std::size_t { 1 };
          if (c >= 0xF0) {
            len = 4;
          } else if (c >= 0xE0) {
            len = 3;
          } else if (c >= 0xC0) {
            len = 2;
          }
          len = std::min(len, stream.size() - i);
          print(stream.substr(i, len));
          i += len;
        } else {
          ++i;
        }
        break;

      case State::ESC:
        if (c == '[') {
          state = State::CSI;
          params.clear();
          param = 0;
          have_param = false;
        } else {
          state = State::TEXT;
        }
        ++i;
        break;

      case State::CSI:
        if (c >= '0' and c <= '9') {
          param = param * 10 + (c - '0');
          have_param = true;
        } else if (c == ';') {
          params.push_back(have_param ? param : 0);
          param = 0;
          have_param = false;
        } else {
          if (have_param) {
            params.push_back(param);
          }
          switch (c) {
          case 'm':
            set_sgr(params);
            break;
          case 'H':
          case 'f':
            move_cursor(params.size() > 0 ? params[0] : 1, params.size() > 1 ? params[1] : 1);
            break;
          case 'h':
          case 'l':
          case '?':
          case 'r':
            break;
          case 'J':
            if (params.size() > 0 and params[0] == 2) {
              for (auto y = 0; y < this->rows; ++y) {
                blank_row(y);
              }
            }
            break;
          case 'K':
            if (params.empty() or params[0] == 0) {
              for (auto x = this->cursor_col; x < this->cols; ++x) {
                this->cell[std::size_t(this->cursor_row)][std::size_t(x)] = " ";
                this->background[std::size_t(this->cursor_row)][std::size_t(x)] = this->background_state;
              }
            }
            break;
          default:
            return false;
          }
          state = State::TEXT;
        }
        ++i;
        break;
      }
    }
    return true;
  }
};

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

void click_frame(std::shared_ptr<Frame> const &frame, int x, int y) {
  drain_events();
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, x, y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, x, y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain_events();
}

void press_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code) {
  drain_events();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain_events();
}

}

void test_IconButton() {
  std::fprintf(stderr, "test_IconButton: preferred size, activation and face-only inversion\n");

  auto &text = dynamic_cast<TextScreen &>(screen);
  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width('M');
  auto line = metrics->get_line_height();

  auto bare = make_component<IconButton>("+", 1);
  assert(bare->get_preferred_size().width == cell);
  assert(bare->get_preferred_size().height == line);

  auto dim = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dim);
  auto content = frame->get_content_pane();
  content->set_background_color(BLACK_COLOR);
  auto button = make_component<IconButton>("+", 1, 1);
  button->set_background_color(BLACK_COLOR);
  button->set_foreground_color(WHITE_COLOR);
  auto sink = make_component<Button>("Sink");
  content->add(button, BorderLayout::NORTH);
  content->add(sink, BorderLayout::SOUTH);
  frame->set_visible(true);
  drain_events();

  assert(button->get_preferred_size().width == 2 * cell);
  assert(button->get_preferred_size().height == line);

  auto clicks = 0;
  button->set_action([&clicks] {
    ++clicks;
  });

  // A click focuses the button and runs the action once.
  sink->request_focus(FocusEvent::Cause::ACTIVATION);
  auto at = button->get_location_on_screen();
  auto local = convert_point_from_screen(at, frame);
  click_frame(frame, local.x, local.y);
  assert(button->is_focus_owner());
  // The press focused the button; the click the terminal synthesizes after
  // the release reaches the press recipient. Dispatch it to the button the
  // way the window's retargeting does.
  screen.post<MouseClickEvent>(button, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, 1, false);
  button->dispatch_event(*screen.get_event_queue().pop());
  assert(clicks == 1);

  // Enter and Space run it while the button keeps the focus.
  press_key(frame, KeyEvent::VK_ENTER);
  assert(clicks == 2);
  press_key(frame, KeyEvent::VK_SPACE);
  assert(clicks == 3);

  // The gesture handler sees press/release/click counts from the button's own
  // listeners, captures the pointer on press, and runs before the action.
  auto gestures = std::vector<IconButton::GestureInfo> { };
  auto clicks_at_click = -1;
  button->set_gesture_handler([&](IconButton::GestureInfo const &info) {
    gestures.push_back(info);
    if (info.gesture == IconButton::Gesture::CLICKED) {
      clicks_at_click = clicks;
    }
  });
  auto hold_press = MousePressEvent { button, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON,
                                      InputEvent::LEFT_BUTTON_DOWN, 0, 0, false };
  button->dispatch_event(hold_press);
  assert(gestures.size() == 1 and gestures[0].gesture == IconButton::Gesture::PRESSED);
  assert(screen.get_mouse_capture() == frame);
  auto hold_release = MousePressEvent { button, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON,
                                        InputEvent::NO_MODIFIERS, 0, 0, false };
  button->dispatch_event(hold_release);
  assert(gestures.size() == 2 and gestures[1].gesture == IconButton::Gesture::RELEASED);
  assert(screen.get_mouse_capture() == nullptr);

  screen.post<MouseClickEvent>(button, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, 1, false);
  button->dispatch_event(*screen.get_event_queue().pop());
  assert(clicks == 4);
  assert(gestures.size() == 3 and gestures[2].gesture == IconButton::Gesture::CLICKED);
  assert(gestures[2].click_count == 1);
  assert(clicks_at_click == 3);

  // A double click reports its count; keyboard activation is not a gesture.
  screen.post<MouseClickEvent>(button, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, 2, false);
  button->dispatch_event(*screen.get_event_queue().pop());
  assert(clicks == 5);
  assert(gestures.size() == 4 and gestures[3].gesture == IconButton::Gesture::CLICKED);
  assert(gestures[3].click_count == 2);
  assert(clicks_at_click == 4);
  press_key(frame, KeyEvent::VK_ENTER);
  assert(clicks == 6);
  assert(gestures.size() == 4);

  // The face cell takes the button's foreground as its background; the gap
  // cell keeps the parent's background.
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto reemit = [&] {
    drain_events();
    text.clear();
    screen.refresh();
    auto bytes = capture.str();
    capture.str({ });
    auto model = VtModel { dim.height, dim.width };
    assert(model.apply(bytes) and "the text screen's emission must decode");
    return model;
  };

  auto focused = reemit();
  auto plus_row = -1;
  auto plus_col = -1;
  for (auto y = 0; y < dim.height and plus_row < 0; ++y) {
    for (auto x = 0; x + 1 < dim.width; ++x) {
      if (focused.cell[std::size_t(y)][std::size_t(x)] == "+") {
        plus_row = y;
        plus_col = x;
        break;
      }
    }
  }
  assert(plus_row >= 0);
  assert(focused.background[std::size_t(plus_row)][std::size_t(plus_col)] == "255,255,255");
  assert(focused.background[std::size_t(plus_row)][std::size_t(plus_col + 1)] == "0,0,0");
  assert(focused.cell[std::size_t(plus_row)][std::size_t(plus_col + 1)] == " ");

  // The same emission with the focus elsewhere leaves the face on the parent
  // background too.
  sink->request_focus(FocusEvent::Cause::ACTIVATION);
  auto unfocused = reemit();
  assert(unfocused.cell[std::size_t(plus_row)][std::size_t(plus_col)] == "+");
  assert(unfocused.background[std::size_t(plus_row)][std::size_t(plus_col)] == "0,0,0");
  assert(unfocused.background[std::size_t(plus_row)][std::size_t(plus_col + 1)] == "0,0,0");

  std::cout.rdbuf(old_cout);
  button->set_gesture_handler({ });
  frame->set_visible(false);
  drain_events();

  std::fprintf(stderr, "test_IconButton: ok\n");
}
