#include <iostream>

#include <cstdio>
#include <cstdlib>
#include <utility>

#include <cstddef>
#include <optional>
#include <string>

#include <tui++/Window.h>
#include <tui++/KeyboardFocusManager.h>

#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>
#include <tui++/terminal/text/TextGraphics.h>
#include <tui++/terminal/sixel/SixelScreen.h>

namespace {

// MSVC marks the POSIX CRT forms deprecated; use its checked counterparts
// there. clang-cl defines _MSC_VER; MinGW and POSIX keep the standard calls.
auto get_env(char const *name) -> std::optional<std::string> {
#if defined(_MSC_VER)
  auto *value = static_cast<char *>(nullptr);
  auto size = std::size_t{ 0 };
  if (_dupenv_s(&value, &size, name) != 0 or value == nullptr) {
    return std::nullopt;
  }
  auto result = std::string{ value };
  std::free(value);
  return result;
#else
  auto const *value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string{ value };
#endif
}

// The formats below convert integers only; sscanf_s needs no buffer sizes for
// those conversions.
template <typename... Args>
auto scan(char const *text, char const *format, Args... args) -> int {
#if defined(_MSC_VER)
  return ::sscanf_s(text, format, args...);
#else
  return std::sscanf(text, format, args...);
#endif
}

// The window a mouse report belongs to: the window that captured the pointer
// while a gesture that may leave it is live (the chrome's move and resize), else
// the one under the pointer. With no window, the posted coordinates stay in
// screen space.
auto mouse_event_window(tui::Point const &point) -> std::shared_ptr<tui::Window> {
  if (auto capture = tui::screen.get_mouse_capture()) {
    return capture;
  }
  return tui::screen.get_window_at(point);
}

} // namespace

using namespace std::string_view_literals;

static std::atomic<unsigned> terminal_ref_counter = 0;
static std::byte terminal_buf[sizeof(tui::Terminal)];
static std::byte screen_buf[std::max(sizeof(tui::TextScreen), sizeof(tui::SixelScreen))];

namespace tui {
Terminal &terminal = reinterpret_cast<Terminal&>(terminal_buf);
Screen &screen = reinterpret_cast<Screen&>(screen_buf);
}

namespace tui {

namespace detail {
volatile std::sig_atomic_t terminal_taken_over = 0;
}

Terminal& Terminal::get_singleton() {
  if (terminal_ref_counter++ == 0) {
    ::new (&terminal) Terminal();
    ::new (&screen) TextScreen();
  }
  return terminal;
}

Terminal::Singleton::Singleton() {
  Terminal::get_singleton();
}

Terminal::Singleton::~Singleton() {
  if (--terminal_ref_counter == 0) {
    screen.~Screen();
    terminal.~Terminal();
  }
}

namespace {

// Whether a mouse report is the platform's popup trigger -- the gesture that
// opens a context menu. A terminal reports both halves of the gesture, so
// the press is made the trigger, the way the X11 toolkits and the classic
// console menus behave: the menu appears under the pointer at once, and the
// release that follows finds the popup's window with no press target of its
// own and is dropped (see WindowMouseEventDispatcher) instead of picking the
// item the menu just opened under the mouse.
bool is_popup_trigger(MousePressEvent::Type type, MousePressEvent::Button button) {
  return type == MousePressEvent::MOUSE_PRESSED and button == MousePressEvent::RIGHT_BUTTON;
}

}

template<typename P, typename ...Params>
static void print_ocs(const P &param, const Params &... params) {
  std::cout << "\x1b]"sv << param;

  [[maybe_unused]] auto add_param = [](const auto &param) {
    std::cout << ';' << param;
  };

  (add_param(params),...);
  // https://learn.microsoft.com/en-us/windows/console/console-virtual-terminal-sequences:
  // BEL (0x7) may be used instead as the terminator, but the longer form is preferred.
  std::cout << "\x1b\\"sv;
}

// The value of one hex digit, or -1.
static int hex_digit(char c) {
  if (c >= '0' and c <= '9') {
    return c - '0';
  } else if (c >= 'a' and c <= 'f') {
    return c - 'a' + 10;
  } else if (c >= 'A' and c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

// The color of an OSC 10/11 reply's spec: "rgb:RRRR/GGGG/BBBB" (xterm answers
// four hex digits per component, others two or one) or "#RRGGBB". The
// components are scaled from however many digits the terminal sent, so
// "rgb:ffff/ffff/ffff" and "#ffffff" both come out white.
std::optional<Color> Terminal::parse_color_spec(std::string_view const &spec) {
  auto component = [](std::string_view const &digits) -> std::optional<uint8_t> {
    if (digits.empty() or digits.size() > 4) {
      return std::nullopt;
    }
    auto value = 0u;
    for (auto &&c : digits) {
      auto digit = hex_digit(c);
      if (digit < 0) {
        return std::nullopt;
      }
      value = value * 16 + unsigned(digit);
    }
    auto max = (1u << (4 * unsigned(digits.size()))) - 1;
    return uint8_t(value * 255 / max);
  };

  if (spec.starts_with("rgb:"sv)) {
    auto rest = spec.substr(4);
    auto channels = std::array<uint8_t, 3> { };
    for (auto i = 0; i < 3; ++i) {
      auto end = rest.find('/');
      auto value = component(rest.substr(0, end));
      if (not value) {
        return std::nullopt;
      }
      channels[std::size_t(i)] = *value;
      rest = end == std::string_view::npos ? std::string_view { } : rest.substr(end + 1);
    }
    return Color { channels[0], channels[1], channels[2] };
  } else if (spec.starts_with('#') and spec.size() == 7) {
    auto channels = std::array<uint8_t, 3> { };
    for (auto i = 0; i < 3; ++i) {
      auto value = component(spec.substr(std::size_t(1 + 2 * i), 2));
      if (not value) {
        return std::nullopt;
      }
      channels[std::size_t(i)] = *value;
    }
    return Color { channels[0], channels[1], channels[2] };
  }
  return std::nullopt;
}

// The color an OSC 10/11 query has been answered with in `reply`, if the
// terminal answered it: the reply is "ESC ] <code> ; <spec> BEL|ST", and
// `code` is "10" for the foreground and "11" for the background.
static std::optional<Color> find_osc_color(std::string_view const &reply, std::string_view const &code) {
  auto header = std::string { "\x1b]" } + std::string(code) + ";";
  auto pos = reply.find(header);
  if (pos == std::string_view::npos) {
    return std::nullopt;
  }

  auto spec = reply.substr(pos + header.size());
  if (auto end = spec.find_first_of("\x07\x1b"); end != std::string_view::npos) {
    spec = spec.substr(0, end);
  }
  return Terminal::parse_color_spec(spec);
}

Terminal::MouseReport Terminal::decode_mouse_report(unsigned code, bool pressed) {
  auto report = MouseReport { };
  report.key_modifiers = (code & 4 ? InputEvent::SHIFT_DOWN : InputEvent::NO_MODIFIERS) | //
                         (code & 8 ? InputEvent::META_DOWN : InputEvent::NO_MODIFIERS) | //
                         (code & 16 ? InputEvent::CTRL_DOWN : InputEvent::NO_MODIFIERS);
  auto button = code & 3;
  if (code & 64) {
    // Wheel (SGR button codes 64..67): the low two bits select the direction.
    report.kind = MouseReport::Kind::WHEEL;
    report.wheel_rotation = button == 0 ? -1 : 1;
  } else if (code & 32) {
    // Motion (SGR button codes 32..35, mode 1003): the low two bits carry the
    // button held during the motion; code 3, the X10 release marker, means no
    // button is held -- a plain move, which the hover tracking needs. Treating
    // code 3 as a held button (an earlier version read it as a right-button
    // drag) turned every plain move into a drag: the sticky button modifier
    // then made presses look like drag continuations, so the dispatcher never
    // retargeted them to the component under the pointer and menu popups never
    // opened.
    if (button == 3) {
      report.kind = MouseReport::Kind::MOVE;
    } else {
      report.kind = MouseReport::Kind::DRAG;
      report.button = MousePressEvent::Button(button);
    }
  } else {
    report.kind = pressed ? MouseReport::Kind::PRESS : MouseReport::Kind::RELEASE;
    report.button = MousePressEvent::Button(button);
  }
  return report;
}

void Terminal::InputParser::new_mouse_event(bool pressed) {
  // A mouse report is button;x;y (SGR 1006); anything shorter is malformed
  // input and must not be turned into an event (or read out of bounds).
  if (this->csi_params.size() < 3) {
    return;
  }

  auto report = decode_mouse_report(this->csi_params[0], pressed);
  auto key_modifiers = report.key_modifiers;
  if (report.kind == MouseReport::Kind::WHEEL and key_modifiers == InputEvent::NO_MODIFIERS) {
    // Some terminals (the Windows console among them) do not encode the held
    // modifiers in a wheel report (SGR bit 4 = Shift, 8 = Meta, 16 = Ctrl);
    // recover them from the platform so Shift+wheel can scroll horizontally.
    key_modifiers = this->terminal.current_key_modifiers();
  }

  auto x = this->csi_params[1] - 1;
  auto y = this->csi_params[2] - 1;
  switch (report.kind) {
  case MouseReport::Kind::PRESS:
    this->terminal.new_mouse_event(MousePressEvent::MOUSE_PRESSED, report.button, key_modifiers, x, y);
    break;
  case MouseReport::Kind::RELEASE:
    this->terminal.new_mouse_event(MousePressEvent::MOUSE_RELEASED, report.button, key_modifiers, x, y);
    break;
  case MouseReport::Kind::DRAG:
    this->terminal.new_mouse_drag_event(report.button, key_modifiers, x, y);
    break;
  case MouseReport::Kind::MOVE:
    this->terminal.new_mouse_move_event(key_modifiers, x, y);
    break;
  case MouseReport::Kind::WHEEL:
    this->terminal.new_mouse_wheel_event(report.wheel_rotation, key_modifiers, x, y);
    break;
  }
}

void Terminal::hide_cursor() {
  reset_option(DECModeOption::CURSOR);
}

void Terminal::show_cursor(std::optional<Cursor> const &cursor) {
  set_option(DECModeOption::CURSOR);
  if (cursor) {
    std::cout << "\x1b["sv << int(cursor->type()) << " q"sv;
  }
}

void Terminal::set_option(Option option) {
  struct SetOption {
    void operator()(const DECModeOption &option) {
      std::cout << "\x1b[?"sv << int(option) << 'h';
    }
    void operator()(const ModifyKeyboardOption &option) {
      std::cout << "\x1b[>0;"sv << int(option) << 'm';
    }
    void operator()(const ModifyCursorKeysOption &option) {
      std::cout << "\x1b[>1;"sv << int(option) << 'm';
    }
    void operator()(const ModifyFunctionKeysOption &option) {
      std::cout << "\x1b[>2;"sv << int(option) << 'm';
    }
    void operator()(const ModifyOtherKeysOption &option) {
      std::cout << "\x1b[>4;"sv << int(option) << 'm';
    }
  };

  std::visit(SetOption { }, option);
  set_options.emplace_back(option);
}

void Terminal::reset_option(Option option) {
  struct ResetOption {
    void operator()(const DECModeOption &option) {
      std::cout << "\x1b[?"sv << int(option) << 'l';
    }
    void operator()(const ModifyKeyboardOption&) {
      std::cout << "\x1b[>0m"sv;
    }
    void operator()(const ModifyCursorKeysOption&) {
      std::cout << "\x1b[>1m"sv;
    }
    void operator()(const ModifyFunctionKeysOption&) {
      std::cout << "\x1b[>2m"sv;
    }
    void operator()(const ModifyOtherKeysOption&) {
      std::cout << "\x1b[>4m"sv;
    }
  };

  std::visit(ResetOption { }, option);

  set_options.erase( //
      std::remove(set_options.begin(), set_options.end(), option), //
      set_options.end());
}

void Terminal::prepare() {
  std::ios_base::sync_with_stdio(false);

  // Snapshot the stream before anything can replace std::cout.rdbuf(), so
  // flush() can tell a capture (tests, tui++perf) apart from the real
  // terminal and bypass stdio only for the latter.
  this->default_stdout_streambuf = std::cout.rdbuf();
}

void Terminal::take_over() {
  if (this->taken_over) {
    return;
  }
  init();
  this->taken_over = true;
  detail::terminal_taken_over = 1;
  // The program may have painted before the loop started; that frame was held
  // back (see flush) and the alternate buffer is empty. Forget what the screen
  // believes the terminal shows and paint the whole tree into it.
  screen.forget_terminal_content();
  screen.refresh();
}

void Terminal::init() {
  set_option(DECModeOption::USE_ALTERNATE_SCREEN_BUFFER);
  reset_option(DECModeOption::LINE_WRAP);
  set_option(DECModeOption::MOUSE_VT200);
  set_option(DECModeOption::MOUSE_ANY_EVENT);
  set_option(DECModeOption::MOUSE_URXVT_EXT_MODE);
  set_option(DECModeOption::MOUSE_SGR_EXT_MODE);
  set_option(DECModeOption::BRACKETED_PASTE);
  set_option(DECModeOption::FOCUS_REPORT);

  // Keep the terminal's default sixel cursor behaviour: the cursor advances
  // past each image's bottom-right corner (the mode set variant makes some
  // terminals stop honoring the cursor position for later images). The
  // graphic screen keeps images short of the bottom-right corner instead.
  reset_option(DECModeOption::SIXEL_DISPLAY_MODE);

  // Ask for the modifiers the legacy encodings fold away, so Shift+Enter
  // arrives as Enter with SHIFT_DOWN instead of a plain CR. Each protocol is
  // ignored by the terminals that do not implement it, and the decoder in
  // Terminal-InputParser.cpp accepts all three:
  //   - win32-input-mode: every key as CSI Vk;Sc;Uc;Kd;Cs;Rc_ (Windows);
  //   - modifyOtherKeys level 1: the keys without an encoding of their own as
  //     CSI 27;mod;code~ (xterm, mintty, iTerm2);
  //   - kitty push flag 1 (disambiguate): the same keys as CSI code;mod u.
  set_option(DECModeOption::WIN32_INPUT_MODE);
  set_option(ModifyOtherKeysOption::ENABLE);
  std::cout << "\x1b[>1u"sv;

  hide_cursor();

  flush();
}

void Terminal::deinit() {
  reset_option(DECModeOption::MOUSE_SGR_EXT_MODE);
  reset_option(DECModeOption::MOUSE_URXVT_EXT_MODE);
  reset_option(DECModeOption::MOUSE_ANY_EVENT);
  reset_option(DECModeOption::MOUSE_VT200);
  reset_option(DECModeOption::BRACKETED_PASTE);
  reset_option(DECModeOption::FOCUS_REPORT);
  reset_option(DECModeOption::USE_ALTERNATE_SCREEN_BUFFER);
  set_option(DECModeOption::SIXEL_DISPLAY_MODE);

  // Undo the keyboard protocols init() enabled. The kitty push is popped, not
  // reset: it is a stack entry, not a mode.
  reset_option(DECModeOption::WIN32_INPUT_MODE);
  reset_option(ModifyOtherKeysOption::ENABLE);
  std::cout << "\x1b[<u"sv;

  // The cursor, line wrap and pointer shape are changed outside the option
  // list (init() hides the cursor and resets line wrap), so restore them here
  // too. This matches RESTORE_SEQUENCE, which the signal handlers emit on
  // abnormal exits.
  std::cout << "\x1b]22;\x1b\\\x1b[?25h\x1b[?7h"sv;
  this->pointer_shape.clear();

  flush();
  detail::terminal_taken_over = 0;
}

void Terminal::set_title(const std::string &title) {
  print_ocs('0', title);
  flush();
}

void Terminal::set_pointer_shape(std::string_view shape) {
  if (shape == this->pointer_shape) {
    return;
  }
  this->pointer_shape.assign(shape);
  print_ocs(22, shape);
  flush();
}

void Terminal::new_resize_event() {
  screen.resized();
}

void Terminal::new_key_event(const Char &c, InputEvent::Modifiers key_modifiers) {
  screen.post_system<KeyEvent>(KeyboardFocusManager::single->get_focused_window(), c, key_modifiers);
}

void Terminal::new_key_event(KeyEvent::KeyCode key_code, InputEvent::Modifiers key_modifiers) {
  screen.post_system<KeyEvent>(KeyboardFocusManager::single->get_focused_window(), KeyEvent::KEY_PRESSED, key_code, key_modifiers);
}

void Terminal::new_key_event(KeyEvent::Type type, const Char &c, InputEvent::Modifiers key_modifiers) {
  screen.post_system<KeyEvent>(KeyboardFocusManager::single->get_focused_window(), type, c, key_modifiers);
}

void Terminal::new_key_event(KeyEvent::Type type, KeyEvent::KeyCode key_code, InputEvent::Modifiers key_modifiers) {
  screen.post_system<KeyEvent>(KeyboardFocusManager::single->get_focused_window(), type, key_code, key_modifiers);
}

void Terminal::new_paste_event(std::string text) {
  // The focus owner receives the block; a window-level key owner has no text
  // component to insert into, so the event is ignored there.
  auto owner = KeyboardFocusManager::single->get_focus_owner();
  if (not owner) {
    return;
  }
  screen.post_system<PasteEvent>(owner, std::move(text));
}

void Terminal::new_terminal_focus_event(bool focused) {
  if (screen.is_terminal_focused() == focused) {
    return;
  }
  screen.terminal_focused = focused;
  if (not focused) {
    // A mouse-up delivered outside the terminal is never reported; drop any
    // capture so the next press is routed by the pointer again.
    screen.set_mouse_capture({ });
  }
  // A focus report is window-level: the focused window hears it and repaints
  // its caret. With no focused window the state is still updated for the
  // windows that are shown later.
  if (auto window = KeyboardFocusManager::single->get_focused_window()) {
    screen.post_system<TerminalFocusEvent>(window, focused);
    window->repaint();
  }
}

void Terminal::new_mouse_event(MousePressEvent::Type type, MousePressEvent::Button button, InputEvent::Modifiers key_modifiers, int x, int y) {
  auto motion = false;
  if ((prev_mouse_event.type == type and prev_mouse_event.button == button) or button == MousePressEvent::NO_BUTTON) {
    if (prev_mouse_event.x == x and prev_mouse_event.y == y) {
      return;
    } else {
      motion = true;
    }
  }

  modifiers = (modifiers & ~(InputEvent::SHIFT_DOWN | InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN)) | key_modifiers;

  if (type == MousePressEvent::MOUSE_PRESSED) {
    if (button != MousePressEvent::NO_BUTTON) {
      modifiers |= to_modifiers(button);
    }
  } else if (type == MousePressEvent::MOUSE_RELEASED) {
    modifiers &= ~to_modifiers(button);
  }

  auto p = screen.convert_mouse_point(x, y);
  auto screen_point = p;

  auto window = mouse_event_window(p);
  if (window) {
    p = convert_point_from_screen(p, window);
  }

  auto post = [&](std::shared_ptr<MouseEvent> event) {
    event->screen_position = screen_point;
    screen.post_system(event);
  };

  if (motion) {
    if (type == MousePressEvent::MOUSE_PRESSED and button != MousePressEvent::NO_BUTTON) {
      post(std::make_shared<MouseDragEvent>(window, button, modifiers, p.x, p.y));
    } else {
      post(std::make_shared<MouseMoveEvent>(window, modifiers, p.x, p.y));
    }
  } else {
    post(std::make_shared<MousePressEvent>(window, type, button, modifiers, p.x, p.y, is_popup_trigger(type, button)));

    if (type == MousePressEvent::MOUSE_PRESSED) {
      prev_mouse_press_time = Clock::now();
    } else if (type == MousePressEvent::MOUSE_RELEASED) {
      auto now = Clock::now();
      if (prev_mouse_event.button == button and (now - prev_mouse_press_time) < mouse_click_detection_timeout) {
        auto same_click = prev_mouse_click.button == button and prev_mouse_click.x == x and prev_mouse_click.y == y;
        auto click_count = 1u;
        if (same_click and (now - prev_mouse_click.time) < mouse_double_click_detection_timeout) {
          click_count = 2;
          prev_mouse_click.time = { };
          prev_mouse_click.button = MousePressEvent::NO_BUTTON;
        } else {
          prev_mouse_click.time = now;
          prev_mouse_click.x = x;
          prev_mouse_click.y = y;
          prev_mouse_click.button = button;
        }
        post(std::make_shared<MouseClickEvent>(window, button, modifiers, p.x, p.y, click_count, is_popup_trigger(type, button)));
      }
    }
  }

  prev_mouse_event.type = type;
  prev_mouse_event.button = button;
  prev_mouse_event.x = x;
  prev_mouse_event.y = y;
}

void Terminal::new_mouse_wheel_event(int wheel_rotation, InputEvent::Modifiers key_modifiers, int x, int y) {
  auto p = screen.convert_mouse_point(x, y);
  auto screen_point = p;

  auto window = screen.get_window_at(p);
  if (window) {
    p = convert_point_from_screen(p, window);
  }

  auto event = std::make_shared<MouseWheelEvent>(window, key_modifiers, p.x, p.y, wheel_rotation);
  event->screen_position = screen_point;
  screen.post_system(event);
}

void Terminal::new_mouse_move_event(InputEvent::Modifiers key_modifiers, int x, int y) {
  // A move report by definition carries no held button (motion with a button
  // held is reported as a drag), so drop any button state left over from a
  // drag whose release the terminal never reported -- the pointer left the
  // terminal window mid-drag. Without this the stale button modifier makes
  // later presses look like drag continuations and the window dispatcher
  // keeps sending them to the old press target instead of the component under
  // the pointer (the symptom that made menu popups impossible to open).
  modifiers = (modifiers & ~(InputEvent::SHIFT_DOWN | InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN | InputEvent::LEFT_BUTTON_DOWN | InputEvent::MIDDLE_BUTTON_DOWN | InputEvent::RIGHT_BUTTON_DOWN)) | key_modifiers;

  // No button is held, so no window gesture can be live: a capture still set
  // here belongs to a gesture whose release was never reported, and keeping it
  // would route the next press to the old window.
  screen.set_mouse_capture({ });

  auto p = screen.convert_mouse_point(x, y);
  auto screen_point = p;
  auto window = screen.get_window_at(p);
  if (window) {
    p = convert_point_from_screen(p, window);
  }

  auto event = std::make_shared<MouseMoveEvent>(window, modifiers, p.x, p.y);
  event->screen_position = screen_point;
  screen.post_system(event);
}

void Terminal::new_mouse_drag_event(MousePressEvent::Button button, InputEvent::Modifiers key_modifiers, int x, int y) {
  modifiers = (modifiers & ~(InputEvent::SHIFT_DOWN | InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN)) | key_modifiers | to_modifiers(button);

  auto p = screen.convert_mouse_point(x, y);
  auto screen_point = p;

  auto window = mouse_event_window(p);
  if (window) {
    p = convert_point_from_screen(p, window);
  }

  auto event = std::make_shared<MouseDragEvent>(window, button, modifiers, p.x, p.y);
  event->screen_position = screen_point;
  screen.post_system(event);
}

Screen& Terminal::get_screen() {
  return screen;
}

std::optional<Dimension> Terminal::query_cell_size_from_terminal() {
  // Ask for the cell size directly and, as a fallback, for the text area in
  // pixels and in characters (the cell size is then pixels / characters).
  std::cout << "\x1b[16t\x1b[14t\x1b[18t" << std::flush;

  auto deadline = Clock::now() + std::chrono::milliseconds(150);
  std::string reply;
  reply.reserve(64);
  InputReader reader { *this };
  while (Clock::now() < deadline) {
    auto ms = std::max(int64_t(1), std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count());
    auto c = reader.get(std::chrono::milliseconds(ms));
    if (c == 0) {
      break; // no more input before the deadline
    }
    reply += c;
    while (auto more = reader.consume()) {
      reply += more;
    }

    // CSI 6 ; height ; width t -- the cell size directly.
    if (auto pos = reply.find("\x1b[6;"); pos != std::string::npos) {
      auto height = 0, width = 0;
      if (scan(reply.c_str() + pos, "\x1b[6;%d;%dt", &height, &width) == 2 and height > 0 and width > 0) {
        return Dimension { width, height };
      }
    }
  }

  // Fallback: text area in pixels (CSI 4 ; h ; w t) divided by the text area
  // in characters (CSI 8 ; r ; c t).
  auto px_h = 0, px_w = 0, ch_h = 0, ch_w = 0;
  if (auto pos = reply.find("\x1b[4;"); pos != std::string::npos) {
    scan(reply.c_str() + pos, "\x1b[4;%d;%dt", &px_h, &px_w);
  }
  if (auto pos = reply.find("\x1b[8;"); pos != std::string::npos) {
    scan(reply.c_str() + pos, "\x1b[8;%d;%dt", &ch_h, &ch_w);
  }
  if (px_h > 0 and px_w > 0 and ch_h > 0 and ch_w > 0) {
    return Dimension { std::max(1, px_w / ch_w), std::max(1, px_h / ch_h) };
  }

  return { };
}

Terminal::DefaultColors Terminal::query_default_colors() {
  if (not this->default_colors_queried) {
    this->default_colors_queried = true;

    // OSC 10 ; ? (foreground) and OSC 11 ; ? (background), with the ST
    // terminator the other queries here use. Terminals that never answer are
    // simply left unanswered: the caller then keeps its own default.
    std::cout << "\x1b]10;?\x1b\\\x1b]11;?\x1b\\" << std::flush;

    auto deadline = Clock::now() + std::chrono::milliseconds(150);
    std::string reply;
    reply.reserve(64);
    InputReader reader { *this };
    while (Clock::now() < deadline) {
      auto ms = std::max(int64_t(1), std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count());
      auto c = reader.get(std::chrono::milliseconds(ms));
      if (c == 0) {
        break; // no more input before the deadline
      }
      reply += c;
      while (auto more = reader.consume()) {
        reply += more;
      }

      this->default_colors.foreground = find_osc_color(reply, "10");
      this->default_colors.background = find_osc_color(reply, "11");
      if (this->default_colors.foreground and this->default_colors.background) {
        break;
      }
    }
  }

  return this->default_colors;
}

Terminal::DeviceAttributes Terminal::query_device_attributes() {
  if (not this->device_attributes_queried) {
    this->device_attributes_queried = true;
    auto &da = this->device_attributes;

    // Primary DA reports what the terminal is; xterm appends Ps = 4 to it
    // when sixel graphics are enabled (a real VT340 reports 62). Secondary
    // DA reports the emulation level: Pp = 2/18/19/32 are the graphics
    // emulations (VT240/VT330/VT340/VT382), and the xterm firmware
    // signature (Pc = 0, patch level Pv >= 95) identifies xterm itself
    // whatever Pp it reports.
    std::cout << "\x1b[c\x1b[>c" << std::flush;

    auto deadline = Clock::now() + std::chrono::milliseconds(250);
    std::string reply;
    reply.reserve(64);
    InputReader reader { *this };
    auto got_primary = false;
    auto got_secondary = false;
    while (Clock::now() < deadline and not (got_primary and got_secondary)) {
      auto ms = std::max(int64_t(1), std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count());
      auto c = reader.get(std::chrono::milliseconds(ms));
      if (c == 0) {
        break; // no more input before the deadline
      }
      reply += c;
      while (auto more = reader.consume()) {
        reply += more;
      }

      // Primary DA: `CSI ? Ps ; ... c`.
      if (auto pos = reply.find("\x1b[?"); pos != std::string::npos) {
        if (auto end = reply.find('c', pos); end != std::string::npos) {
          da.answered = true;
          got_primary = true;
          auto val = 0;
          for (auto i = pos + 3; i < end; ++i) {
            if (reply[std::size_t(i)] == ';') {
              if (val == 4 or val == 62) {
                da.has_graphics = true;
              }
              val = 0;
            } else if (reply[std::size_t(i)] >= '0' and reply[std::size_t(i)] <= '9') {
              val = val * 10 + (reply[std::size_t(i)] - '0');
            }
          }
          if (val == 4 or val == 62) {
            da.has_graphics = true;
          }
        }
      }

      // Secondary DA: `CSI > Pp ; Pv ; Pc c`.
      if (auto pos = reply.find("\x1b[>"); pos != std::string::npos) {
        if (auto end = reply.find('c', pos); end != std::string::npos) {
          da.answered = true;
          got_secondary = true;
          auto pp = 0, pv = 0, pc = -1;
          if (scan(reply.c_str() + pos + 3, "%d;%d;%d", &pp, &pv, &pc) == 3) {
            if (pp == 2 or pp == 18 or pp == 19 or pp == 32) {
              da.has_graphics = true; // a graphics emulation
            }
            if (pc == 0 and pv >= 95) {
              da.is_xterm = true; // an xterm, whatever emulation it reports
            }
          }
        }
      }
    }
  }

  return this->device_attributes;
}

std::optional<bool> Terminal::query_graphics_support() {
  // Sixel is available when the terminal reports a graphics emulation; it
  // is known absent when the terminal identifies itself as an xterm-style
  // emulation without graphics (so the caller can fail with an explanation
  // instead of drawing a black screen); an unrecognized or silent terminal
  // (Windows Terminal and others) yields an empty optional.
  auto da = query_device_attributes();
  if (not da.answered) {
    return { };
  }
  if (da.has_graphics) {
    return true;
  }
  if (da.is_xterm) {
    return false;
  }
  return { };
}

std::optional<Dimension> Terminal::query_graphics_geometry() {
  // Diagnostic override: TUI_SIXEL_MAX=WxH pins the image-size limit so the
  // tiled flush can be exercised on terminals that answer no query
  // (Windows Terminal) or that ignore it.
  if (auto env = get_env("TUI_SIXEL_MAX")) {
    auto w = 0, h = 0;
    if (scan(env->c_str(), "%dx%d", &w, &h) == 2 and w > 0 and h > 0) {
      return Dimension { w, h };
    }
  }

  // XTSMGRAPHICS `CSI ? 2 ; 4 S`: item 2 (sixel geometry), action 4 (read
  // the maximum allowed value). xterm replies `CSI ? 2 ; 0 ; W ; H S` with
  // the maxGraphicSize dimensions; terminals without the control (Windows
  // Terminal) answer nothing.
  std::cout << "\x1b[?2;4S" << std::flush;

  auto deadline = Clock::now() + std::chrono::milliseconds(250);
  std::string reply;
  reply.reserve(64);
  InputReader reader { *this };
  while (Clock::now() < deadline) {
    auto ms = std::max(int64_t(1), std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count());
    auto c = reader.get(std::chrono::milliseconds(ms));
    if (c == 0) {
      break;
    }
    reply += c;
    while (auto more = reader.consume()) {
      reply += more;
    }

    if (auto pos = reply.find("\x1b[?2;"); pos != std::string::npos) {
      // The reply is `CSI ? 2 ; Ps ; W ; H S`; parse from the sequence start
      // so the offset into the parameters cannot drift (the prefix is five
      // characters: ESC [ ? 2 ;).
      auto status = 0, width = 0, height = 0;
      if (scan(reply.c_str() + pos, "\x1b[?2;%d;%d;%dS", &status, &width, &height) == 3 and width > 0 and height > 0) {
        return Dimension { width, height };
      }
    }
  }

  // No XTSMGRAPHICS answer. xterm builds that predate the control still
  // truncate every image at their limit, whose default is 1000x1000;
  // identify xterm by its Secondary DA firmware signature and assume the
  // default so images are tiled under it. Terminals without the control and
  // without that signature (Windows Terminal) have no limit and get none.
  if (query_device_attributes().is_xterm) {
    return Dimension { 1000, 1000 };
  }

  return { };
}

namespace {

std::string lowercase(std::string_view text) {
  auto result = std::string { text };
  for (auto &c : result) {
    if (c >= 'A' and c <= 'Z') {
      c = char(c - 'A' + 'a');
    }
  }
  return result;
}

Terminal::ColorDepth detect_color_depth() {
  if (auto env = get_env("TUI_COLOR_DEPTH")) {
    auto value = lowercase(*env);
    if (value == "truecolor" or value == "24bit") {
      return Terminal::ColorDepth::TRUECOLOR;
    }
    if (value == "256") {
      return Terminal::ColorDepth::XTERM256;
    }
    if (value == "88" or value == "88color") {
      return Terminal::ColorDepth::XTERM88;
    }
    if (value == "16" or value == "ansi") {
      return Terminal::ColorDepth::ANSI16;
    }
  }
  if (auto env = get_env("COLORTERM")) {
    auto value = lowercase(*env);
    if (value.find("truecolor") != std::string::npos or value.find("24bit") != std::string::npos) {
      return Terminal::ColorDepth::TRUECOLOR;
    }
  }
  // Terminals that support 24-bit color without always setting COLORTERM:
  // Windows Terminal, and the common macOS/POSIX emulators with a program id.
  if (get_env("WT_SESSION")) {
    return Terminal::ColorDepth::TRUECOLOR;
  }
  if (auto env = get_env("TERM_PROGRAM")) {
    auto value = lowercase(*env);
    if (value == "iterm.app" or value == "wezterm" or value == "vscode" or value == "ghostty" or value == "kitty") {
      return Terminal::ColorDepth::TRUECOLOR;
    }
  }
  if (auto env = get_env("TERM")) {
    auto value = lowercase(*env);
    if (value.find("truecolor") != std::string::npos or value.find("direct") != std::string::npos) {
      return Terminal::ColorDepth::TRUECOLOR;
    }
    if (value.find("256color") != std::string::npos) {
      return Terminal::ColorDepth::XTERM256;
    }
    if (value.find("88color") != std::string::npos) {
      return Terminal::ColorDepth::XTERM88;
    }
    if (value.find("16color") != std::string::npos or value == "ansi" or value == "linux" or value.find("cygwin") != std::string::npos) {
      return Terminal::ColorDepth::ANSI16;
    }
  }
  return Terminal::ColorDepth::TRUECOLOR;
}

}

void Terminal::set_type(std::string_view type) {
  if (this->type != type) {
    if (type == "sixel" and not get_env("TUI_FORCE_SIXEL")) {
      if (auto support = query_graphics_support(); support.has_value() and not *support) {
        // The terminal identified itself as one without sixel graphics;
        // drawing would produce a blank screen. Leave the alternate screen
        // buffer before printing so the explanation stays visible.
        std::cout << "\x1b[?1049l"sv;
        std::cout << "tui++: sixel graphics are not enabled in this terminal.\n"
                     "  xterm: start it with sixel enabled, e.g.   xterm -ti 340\n"
                     "  (requires an xterm built with sixel support)\n"
                     "  To skip this check, run with TUI_FORCE_SIXEL=1\n" << std::flush;
        std::exit(1);
      }
    }

    // The screen owns the pending timer entries and the window stack, but the
    // widgets that started their timers and the showing windows outlive the
    // swap. Carry both across, or the timers stay running with nothing to fire
    // them and the windows are never painted or hit-tested on the new screen.
    auto timers = std::move(screen.timers);
    auto windows = std::move(screen.windows);

    screen.~Screen();

    if (type == "sixel") {
      ::new (&screen) SixelScreen(this->taken_over);
    } else {
      ::new (&screen) TextScreen();
    }

    screen.timers = std::move(timers);
    screen.adopt_windows(std::move(windows));
    this->type = type;
  }
}

Terminal::ColorDepth Terminal::get_color_depth() const {
  return this->color_depth_override.value_or(detect_color_depth());
}

void Terminal::set_color_depth(ColorDepth depth) {
  this->color_depth_override = depth;
  if (auto text = dynamic_cast<TextScreen *>(&screen)) {
    text->set_color_depth(depth);
  }
}

Terminal& Terminal::write(const char *data, size_t size) {
  // Buffer the fragment: a repaint emits many tiny sequences (cursor moves,
  // SGR and single glyphs), and writing each one to the tty as it is produced
  // lets the terminal redraw after every fragment. flush() writes the whole
  // frame in one burst, so the terminal repaints once.
  this->output_buffer.append(data, size);
  return *this;
}

void Terminal::flush() {
  // Write everything buffered since the previous flush in a single burst.
  // When the stream still has the streambuf it was created with, no capture
  // is installed: the burst goes straight to the OS handle. The stdio flush
  // that std::cout would otherwise need is a synchronous round trip into the
  // console driver, and a scroll repaint re-emits a few KB every frame -- the
  // round trip, not the bytes, is what made repainting slow. When a test or
  // probe replaced std::cout.rdbuf(), the stream path keeps their capture
  // working. Any direct std::cout output (mode sets, title, cursor shape,
  // queries) flushes immediately after being written, so the stream is empty
  // here and the tail flush stays ordered with the burst.
  if (not this->output_buffer.empty()) {
    if (this->record_output) {
      this->record_output->write(this->output_buffer.data(), std::streamsize(this->output_buffer.size()));
      this->record_output->put('\0');
      this->record_output->flush();
    }
    if (std::cout.rdbuf() == this->default_stdout_streambuf) {
      // Before the first loop takes the display over, the main screen is not
      // ours: a frame written now would sit there after the alternate buffer
      // is left. Takeover repaints the whole screen instead.
      if (this->taken_over) {
        write_direct(this->output_buffer.data(), this->output_buffer.size());
      }
    } else {
      // A test or probe captures the stream and expects the frame even
      // without a loop.
      std::cout.write(this->output_buffer.data(), this->output_buffer.size());
    }
    this->output_buffer.clear();
  }
  std::cout << std::flush;
}

Terminal& operator<<(Terminal &term, std::string_view const &value) {
  return term.write(value.data(), value.size());
}

Terminal& operator<<(Terminal &term, std::string const &value) {
  return term.write(value.data(), value.size());
}

Terminal& operator<<(Terminal &term, char value) {
  return term.write(&value, 1);
}

Terminal& operator<<(Terminal &term, unsigned value) {
  char buf[16];
  auto &&result = std::to_chars(buf, buf + std::size(buf), value);
  return term.write(buf, result.ptr - buf);
}

Terminal& operator<<(Terminal &term, signed value) {
  char buf[16];
  auto &&result = std::to_chars(buf, buf + std::size(buf), value);
  return term.write(buf, result.ptr - buf);
}

}
