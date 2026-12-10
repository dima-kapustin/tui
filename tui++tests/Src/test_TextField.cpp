// The TextField. The test drives a real field inside a frame on the text
// screen and exercises the classic command set -- caret navigation (plain,
// word-wise, Home/End, with the Shift selection variants), typing and
// deletion, select-all, the clipboard actions and undo/redo, the Enter
// ActionEvent, the mouse gestures (click, drag, double-click), the read-only
// mode and the placeholder hint.

#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/RootPane.h>
#include <tui++/Screen.h>
#include <tui++/TextField.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TextFieldUI.h>

#include <tui++/event/Event.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <chrono>
#include <cstdio>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

using namespace tui;

namespace {

#define CHECK(condition) \
  do { \
    if (not(condition)) { \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
      std::abort(); \
    } \
  } while (0)

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

std::shared_ptr<Event> dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::Type type, KeyEvent::KeyCode code, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, type, code, modifiers);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
  return event;
}

std::shared_ptr<Event> dispatch_typed(std::shared_ptr<Frame> const &frame, Char c, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, c, modifiers);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
  return event;
}

// Presses and releases the left button at (x, y), window-local, through the
// window's normal dispatch path (the way the terminal input does).
void click_window(std::shared_ptr<Window> const &window, int x, int y, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<MousePressEvent>(window, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, modifiers | InputEvent::LEFT_BUTTON_DOWN, x, y, false);
  window->dispatch_event(*screen.get_event_queue().pop());
  screen.post<MousePressEvent>(window, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, modifiers, x, y, false);
  window->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

// The double-click that follows a press/release pair: the terminal synthesizes
// it with its click counter (see Terminal's mouse state machine).
void click_window_twice(std::shared_ptr<Window> const &window, int x, int y) {
  click_window(window, x, y);
  drain();
  screen.post<MouseClickEvent>(window, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, x, y, 2, false);
  window->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

}

// The hint: painted while the content is empty (focused or not), never part
// of the content, and themed by TextField.PlaceholderColor.
static void test_placeholder() {
  auto laf = screen.get_look_and_feel();
  auto &text = dynamic_cast<TextScreen &>(screen);

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto content = frame->get_content_pane();
  auto field = make_component<TextField>(12);
  field->set_placeholder("Type here");
  auto sink = make_component<Button>("Sink");
  content->add(field, BorderLayout::NORTH);
  content->add(sink, BorderLayout::SOUTH);
  frame->set_visible(true);
  drain();

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto paint = [&] {
    drain();
    text.clear();
    screen.refresh();
    auto bytes = capture.str();
    capture.str({ });
    return bytes;
  };

  // Unfocused and empty: the whole hint is one glyph run.
  sink->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(paint().find("Type here") != std::string::npos);

  // Focused and empty: the hint stays; the caret covers its first glyph.
  field->request_input_focus();
  CHECK(paint().find("ype here") != std::string::npos);

  // Content replaces the hint; clearing the content brings it back.
  field->set_text("abc");
  CHECK(paint().find("Type here") == std::string::npos);
  field->set_text("");
  sink->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(paint().find("Type here") != std::string::npos);

  // The hint is not content.
  CHECK(field->get_text().empty());
  CHECK(field->get_placeholder() == "Type here");
  field->select_all();
  CHECK(not field->has_selection());
  CHECK(not field->can_undo());

  // The hint does not size the field.
  auto auto_field = make_component<TextField>();
  auto before = auto_field->get_preferred_size();
  auto_field->set_placeholder("A long hint");
  auto after = auto_field->get_preferred_size();
  CHECK(before.width == after.width and before.height == after.height);

  // It is painted in the theme's placeholder color.
  laf->load_theme_text("TextField {\n    PlaceholderColor: #123456\n}\n");
  text.set_color_depth(Terminal::ColorDepth::TRUECOLOR);
  auto colored = paint();
  CHECK(colored.find("\x1b[38;2;18;52;86m") != std::string::npos);
  CHECK(colored.find("Type here") != std::string::npos);

  CHECK(laf->load_theme({ }));
  text.set_color_depth(Terminal::ColorDepth::TRUECOLOR);
  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain();
}

// A field laid out inside a frame, focused, with its text replaced per
// scenario. Returns the frame; the field is reachable through it, but the
// tests keep their own handle.
static std::shared_ptr<Frame> show_field(std::shared_ptr<TextField> const &field) {
  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  field->set_bounds(1, 1, 40, 1);
  frame->get_content_pane()->add(field);
  frame->set_visible(true);
  drain();
  field->request_input_focus();
  return frame;
}

void test_text_field() {
  std::fprintf(stderr, "test_text_field: caret, selection, editing and clipboard commands\n");
  terminal.set_type("text");

  auto field = make_component<TextField>("hello world");
  auto frame = show_field(field);
  CHECK(field->is_focus_owner());

  // The field's look is a TextFieldUI delegate; its face comes from the theme.
  CHECK(field->get_ui());
  CHECK(field->get_background_color().has_value());
  CHECK(field->get_foreground_color().has_value());

  // ---- content and caret ----
  CHECK(field->get_text() == "hello world");
  CHECK(field->get_caret_position() == 0); // set_text leaves the caret at the start
  CHECK(not field->has_selection());

  field->set_caret_position(11);
  dispatch_typed(frame, Char('!'));
  CHECK(field->get_text() == "hello world!");
  CHECK(field->get_caret_position() == 12);

  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_BACK_SPACE);
  CHECK(field->get_text() == "hello world");

  // The parser reports the space bar as a pressed key, like TextArea.
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_SPACE);
  CHECK(field->get_text() == "hello world ");
  CHECK(field->get_caret_position() == 12);

  field->set_text("hello world");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_HOME);
  CHECK(field->get_caret_position() == 0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DELETE);
  CHECK(field->get_text() == "ello world");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_END);
  CHECK(field->get_caret_position() == 10);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_BACK_SPACE);
  CHECK(field->get_text() == "ello worl");

  // ---- Shift+arrows select; a plain arrow collapses the selection ----
  field->set_text("abcdef");
  field->set_caret_position(6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT, InputEvent::SHIFT_DOWN);
  CHECK(field->get_caret_position() == 5);
  CHECK(field->get_selection_start() == 5 and field->get_selection_end() == 6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT, InputEvent::SHIFT_DOWN);
  CHECK(field->get_selection_start() == 4 and field->get_selection_end() == 6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT);
  CHECK(field->get_caret_position() == 4); // collapsed to the selection's edge
  CHECK(not field->has_selection());

  // Typing replaces the selection.
  field->set_text("abcdef");
  field->set_caret_position(6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT, InputEvent::SHIFT_DOWN);
  CHECK(field->get_selection_start() == 5 and field->get_selection_end() == 6);
  dispatch_typed(frame, Char('X'));
  CHECK(field->get_text() == "abcdeX");
  CHECK(field->get_caret_position() == 6);

  // A pressed space replaces the selection like a typed character.
  field->set_text("ab");
  field->select(0, 1);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_SPACE);
  CHECK(field->get_text() == " b");
  CHECK(field->get_caret_position() == 1);

  field->set_text("abcdeX");
  // ---- select-all, then typing replaces everything ----
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_A, InputEvent::CTRL_DOWN);
  CHECK(field->get_selection_start() == 0 and field->get_selection_end() == 6);
  dispatch_typed(frame, Char('Z'));
  CHECK(field->get_text() == "Z");

  // Shift+Home / Shift+End select to the field's edges.
  field->set_text("abcdef");
  field->set_caret_position(6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_HOME, InputEvent::SHIFT_DOWN);
  CHECK(field->has_selection() and field->get_selection_start() == 0 and field->get_selection_end() == 6);

  // ---- word-wise navigation and selection (Ctrl / Ctrl+Shift arrows) ----
  field->set_text("one two three");
  field->set_caret_position(field->get_text().size());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN);
  CHECK(field->get_caret_position() == 8); // the start of "three"
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN | InputEvent::SHIFT_DOWN);
  CHECK(field->get_selection_start() == 4 and field->get_selection_end() == 8); // "two" plus the space before it
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(field->get_caret_position() == 8);
  CHECK(not field->has_selection());

  // Ctrl+Backspace / Ctrl+Delete delete a word.
  field->set_text("one two");
  field->set_caret_position(7);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_BACK_SPACE, InputEvent::CTRL_DOWN);
  CHECK(field->get_text() == "one ");
  field->set_caret_position(0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DELETE, InputEvent::CTRL_DOWN);
  CHECK(field->get_text() == " ");

  // ---- clipboard: copy, cut, paste (Ctrl and the classic chords) ----
  field->set_text("copy me");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_A, InputEvent::CTRL_DOWN);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_C, InputEvent::CTRL_DOWN);
  CHECK(Clipboard::get_text() == "copy me");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_X, InputEvent::CTRL_DOWN);
  CHECK(field->get_text().empty());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_V, InputEvent::CTRL_DOWN);
  CHECK(field->get_text() == "copy me");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_V, InputEvent::CTRL_DOWN);
  CHECK(field->get_text() == "copy mecopy me");

  // Shift+Insert pastes and Ctrl+Insert copies (the Windows chords).
  field->set_text("chord");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_A, InputEvent::CTRL_DOWN);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_INSERT, InputEvent::CTRL_DOWN);
  CHECK(Clipboard::get_text() == "chord");
  field->set_text("");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_INSERT, InputEvent::SHIFT_DOWN);
  CHECK(field->get_text() == "chord");

  // Shift+Delete cuts (the classic Windows chord).
  field->set_text("cut me");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_A, InputEvent::CTRL_DOWN);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DELETE, InputEvent::SHIFT_DOWN);
  CHECK(field->get_text().empty());
  CHECK(Clipboard::get_text() == "cut me");

  // A multi-line paste into the single-line field flattens its line breaks.
  Clipboard::set_text("multi\r\nline\ntext");
  field->set_text("");
  field->paste();
  CHECK(field->get_text() == "multi line text");

  // A paste replaces the selection.
  Clipboard::set_text("new");
  field->set_text("old text");
  field->select(0, 3);
  field->paste();
  CHECK(field->get_text() == "new text");

  // ---- undo and redo (Ctrl+Z / Ctrl+Y) ----
  field->set_text("abc");
  field->set_caret_position(3);
  dispatch_typed(frame, Char('d'));
  CHECK(field->get_text() == "abcd");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_Z, InputEvent::CTRL_DOWN);
  CHECK(field->get_text() == "abc");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_Y, InputEvent::CTRL_DOWN);
  CHECK(field->get_text() == "abcd");

  // ---- Enter fires the ActionEvent ----
  auto actions = std::vector<std::string> { };
  auto listener = [&actions](ActionEvent &e) {
    actions.push_back(e.action_command);
  };
  field->add_listener(listener);
  field->set_text("commit me");
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER)->consumed);
  CHECK(actions.size() == 1 and actions.back() == "commit me");

  // A field with a listener to notify keeps Enter; without one it leaves the
  // key to the window, where it clicks the window's default button (the
  // field's action is only enabled while a listener is there to accept its
  // content).
  auto ok = make_component<Button>("OK");
  auto ok_actions = 0;
  ok->add_listener([&ok_actions](ActionEvent &) {
    ++ok_actions;
  });
  frame->get_content_pane()->add(ok);
  frame->get_root_pane()->set_default_dutton(ok);
  drain();
  CHECK(field->is_focus_owner());

  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER)->consumed);
  CHECK(actions.size() == 2);
  CHECK(ok_actions == 0);

  field->remove_listener(listener);
  // The stroke reaches the root pane's binding, which consumes it as it
  // clicks the button.
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER)->consumed);
  CHECK(ok_actions == 1);
  CHECK(actions.size() == 2);

  // ---- the mouse: click places the caret, drag selects, double-click
  // selects the word ----
  field->set_text("hello world");
  auto origin = convert_point_from_screen(field->get_location_on_screen(), frame);
  click_window(frame, origin.x + 1 + 2, origin.y); // the cell of the third glyph
  CHECK(field->get_caret_position() == 2);
  CHECK(not field->has_selection());

  // The drags arrive through the screen listener (the press registered it),
  // so the press is dispatched without its release: the button stays down
  // while the drags extend the selection from the press point.
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, origin.x + 1 + 2, origin.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  auto drag = std::make_shared<MouseDragEvent>(field, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, 1 + 5, 0);
  screen.notify_listeners(*drag);
  CHECK(field->get_selection_start() == 2 and field->get_selection_end() == 5);
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, origin.x + 1 + 5, origin.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();

  // A double-click selects the word under the pointer.
  click_window_twice(frame, origin.x + 1 + 8, origin.y); // inside "world"
  CHECK(field->get_selection_start() == 6 and field->get_selection_end() == 11);
  CHECK(field->get_text() == "hello world"); // selecting changed nothing

  // ---- read-only mode: the caret and the selection still work, the edits
  // do not ----
  field->set_editable(false);
  field->set_text("read only");
  dispatch_typed(frame, Char('!'));
  CHECK(field->get_text() == "read only");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_BACK_SPACE);
  CHECK(field->get_text() == "read only");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_SPACE);
  CHECK(field->get_text() == "read only");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_HOME);
  CHECK(field->get_caret_position() == 0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_END, InputEvent::SHIFT_DOWN);
  CHECK(field->has_selection());
  field->copy();
  CHECK(Clipboard::get_text() == "read only");
  field->set_editable(true);

  // ---- columns size the preferred width ----
  field->set_text("");
  field->set_columns(10);
  auto narrow = field->get_preferred_size();
  field->set_columns(20);
  auto wide = field->get_preferred_size();
  CHECK(wide.width > narrow.width);

  // ---- UTF-8 content: caret and selection positions are byte offsets ----
  field->set_text("aé日b"); // 1 + 2 + 3 + 1 bytes
  CHECK(field->get_text() == "aé日b");
  CHECK(field->get_text().size() == 7);

  field->set_caret_position(0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 1);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 3);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 7);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 7);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT);
  CHECK(field->get_caret_position() == 6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT);
  CHECK(field->get_caret_position() == 3);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT);
  CHECK(field->get_caret_position() == 1);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT);
  CHECK(field->get_caret_position() == 0);

  // Backspace and Delete remove a whole character, not one byte.
  field->set_text("aé日b");
  field->set_caret_position(3);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_BACK_SPACE);
  CHECK(field->get_text() == "a日b");
  CHECK(field->get_caret_position() == 1);
  field->set_text("aé日b");
  field->set_caret_position(3);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DELETE);
  CHECK(field->get_text() == "aéb");
  CHECK(field->get_caret_position() == 3);

  // Word navigation stops on character boundaries across multi-byte text.
  field->set_text("one é two");
  field->set_caret_position(0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(field->get_caret_position() == 3);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(field->get_caret_position() == 6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(field->get_caret_position() == 10);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN);
  CHECK(field->get_caret_position() == 7);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN);
  CHECK(field->get_caret_position() == 4);

  // Selection and copy use the byte range and never split a character.
  field->set_text("aé日b");
  field->select(1, 3);
  field->copy();
  CHECK(Clipboard::get_text() == "é");
  field->select(3, 6);
  field->copy();
  CHECK(Clipboard::get_text() == "日");

  // A programmatic offset inside a character snaps back to its start.
  field->set_text("é");
  field->set_caret_position(1);
  CHECK(field->get_caret_position() == 0);
  field->select(0, 1);
  CHECK(field->get_selection_start() == 0);
  CHECK(field->get_selection_end() == 0);

  // Malformed bytes are dropped at the edit boundary, so every stored offset
  // is on a character boundary.
  field->set_text(std::string("A\x80", 2));
  CHECK(field->get_text() == "A");
  field->set_caret_position(0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 1);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT);
  CHECK(field->get_caret_position() == 0);
  field->set_text(std::string("\x80X", 2));
  CHECK(field->get_text() == "X");
  field->set_caret_position(0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DELETE);
  CHECK(field->get_text().empty());
  field->set_text(std::string("\xC1\x81", 2)); // overlong 'A'
  CHECK(field->get_text() == "A");

  // A non-scalar typed code point is ignored instead of storing a surrogate.
  field->set_text("x");
  field->set_caret_position(1);
  dispatch_typed(frame, Char(char32_t(0xD800)));
  CHECK(field->get_text() == "x");

  // The four-byte emoji is one character for movement and deletion.
  field->set_text("a😀b");
  CHECK(field->get_text().size() == 6);
  field->set_caret_position(1);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 5);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT);
  CHECK(field->get_caret_position() == 6);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_LEFT);
  CHECK(field->get_caret_position() == 5);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_BACK_SPACE);
  CHECK(field->get_text() == "ab");
  CHECK(field->get_caret_position() == 1);

  // Shift+arrow extends the selection by a whole character.
  field->set_text("aé");
  field->set_caret_position(1);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_RIGHT, InputEvent::SHIFT_DOWN);
  CHECK(field->get_caret_position() == 3);
  CHECK(field->get_selection_start() == 1 and field->get_selection_end() == 3);

  // get_text returns the field's own content; assigning or replacing with it
  // must copy before the edit.
  field->set_text("alias");
  field->set_text(field->get_text());
  CHECK(field->get_text() == "alias");
  field->select(1, 4); // "lia"
  field->replace_selection(field->get_text());
  CHECK(field->get_text() == "aaliass");
  CHECK(field->get_caret_position() == 6);

  // Pasting flattens CR/LF without touching a multi-byte sequence.
  Clipboard::set_text("é\r\n日");
  field->set_text("");
  field->paste();
  CHECK(field->get_text() == "é 日");

  // The mouse hit test returns byte offsets, and a double-click selects the
  // non-ASCII word around the click.
  field->set_text("aé");
  field->set_caret_position(0);
  click_window(frame, origin.x + 1 + 1, origin.y); // the cell of é
  CHECK(field->get_caret_position() == 1);
  click_window(frame, origin.x + 1 + 2, origin.y); // past the content
  CHECK(field->get_caret_position() == 3);
  click_window_twice(frame, origin.x + 1 + 1, origin.y);
  CHECK(field->get_selection_start() == 0 and field->get_selection_end() == 3);

  frame->set_visible(false);
  drain();

  test_placeholder();

  std::fprintf(stderr, "test_text_field: ok\n");
}
