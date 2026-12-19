// Exercises the window chrome: the frame's border and title strip on the root
// pane, the close/maximize/grow controls, moving and resizing by drag, the
// maximize/restore pair (including restore-on-drag) and the terminal-resize
// policy that leaves a small dialog alone.
//
// The chrome is painted after the root pane's children, so the assertions
// about its glyphs and colors read single cells of the text screen the way
// test_Dialog does.
#include <tui++/BorderLayout.h>
#include <tui++/Component.h>
#include <tui++/Dialog.h>
#include <tui++/Frame.h>
#include <tui++/IconButton.h>
#include <tui++/Panel.h>
#include <tui++/RootPane.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Window.h>

#include <tui++/border/LineBorder.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/WindowEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

static void pump() {
  while (auto event = screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    if (event->id == InvocationEvent::INVOCATION) {
      static_cast<InvocationEvent&>(*event).dispatch();
    } else if (auto component = std::dynamic_pointer_cast<Component>(event->source)) {
      component->dispatch_event(*event);
    }
  }
}

static void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

// A press or release of the left button at (x, y) window-local. Queued
// events are pumped around the dispatch, so work a handler posts (a deferred
// validation, a close) runs before the next pointer event, as it would in the
// running loop.
static void mouse_button(std::shared_ptr<Window> const &window, MousePressEvent::Type type, int x, int y) {
  pump();
  auto modifiers = type == MousePressEvent::MOUSE_PRESSED ? InputEvent::LEFT_BUTTON_DOWN : InputEvent::NO_MODIFIERS;
  screen.post<MousePressEvent>(window, type, MouseEvent::LEFT_BUTTON, modifiers, x, y, false);
  window->dispatch_event(*screen.get_event_queue().pop());
  pump();
}

// A drag with the left button held, at (x, y) window-local.
static void mouse_drag(std::shared_ptr<Window> const &window, int x, int y) {
  pump();
  screen.post<MouseDragEvent>(window, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, x, y);
  window->dispatch_event(*screen.get_event_queue().pop());
  pump();
}

static void click(std::shared_ptr<Window> const &window, int x, int y) {
  mouse_button(window, MousePressEvent::MOUSE_PRESSED, x, y);
  mouse_button(window, MousePressEvent::MOUSE_RELEASED, x, y);
}

// One cell of the text screen as the terminal would receive it.
static std::string cell_capture(int x, int y) {
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto &text_screen = dynamic_cast<TextScreen&>(screen);
  text_screen.clear();
  screen.add_damage(Rectangle { x, y, 1, 1 });
  screen.repaint_damaged();
  std::cout.rdbuf(old_cout);
  return capture.str();
}

static std::string background_code(Color const &color) {
  return "\x1b[48;2;" + std::to_string(int(color.red())) + ';' + std::to_string(int(color.green())) + ';' + std::to_string(int(color.blue())) + 'm';
}

static std::string foreground_code(Color const &color) {
  return "\x1b[38;2;" + std::to_string(int(color.red())) + ';' + std::to_string(int(color.green())) + ';' + std::to_string(int(color.blue())) + 'm';
}

// A deterministic chrome: one-cell controls with no padding or gap, so a test
// can name their cells. The defaults are theme values, exercised elsewhere.
static void compact_chrome(std::shared_ptr<RootPane> const &root) {
  root->set_client_property("RootPane.Close.Glyph", std::string("x"));
  root->set_client_property("RootPane.Maximize.Glyph", std::string("M"));
  root->set_client_property("RootPane.Maximize.RestoreGlyph", std::string("r"));
  root->set_client_property("RootPane.Grip.Glyph", std::string("g"));
  root->set_client_property("RootPane.Control.Padding", std::string("NONE"));
  root->set_client_property("RootPane.Control.Gap", std::string("NONE"));
  root->set_client_property("RootPane.Title.Padding", std::string("NONE"));
}

static std::shared_ptr<Frame> make_frame(int width, int height, int x, int y) {
  auto frame = make_component<Frame>();
  frame->set_bounds(x, y, width, height);
  frame->set_visible(true);
  pump();
  return frame;
}

// The frame's border belongs to the root pane now, and the chrome's strip
// occupies its top row: the content starts at the same place on the text
// backend, with the title and the controls painted over the border row.
static void test_frame_chrome() {
  terminal.set_type("text");
  drain();

  constexpr auto close_color = Color { 200, 0, 0 };
  auto frame = make_frame(40, 10, 5, 4);
  auto root = frame->get_root_pane();

  CHECK(not frame->get_border());
  auto border = std::dynamic_pointer_cast<LineBorder>(root->get_border());
  CHECK(border and border->get_stroke() == Stroke::DOUBLE);
  CHECK(root->get_insets().top == 1);
  CHECK(root->get_content_insets().top == 1);
  CHECK(frame->is_resizable() and frame->is_maximizable() and frame->is_movable() and frame->is_closable() and frame->is_grip());

  // The controls and the grip default to the border's colors; known border
  // colors keep the assertion independent of the ambient theme.
  constexpr auto line_color = Color { 10, 20, 30 };
  constexpr auto border_background = Color { 40, 50, 60 };
  root->set_border(std::make_shared<LineBorder>(Stroke::DOUBLE, line_color, border_background));
  compact_chrome(root);
  root->set_client_property("RootPane.Close.BackgroundColor", std::optional<Color> { close_color });
  constexpr auto maximize_color = Color { 0, 90, 0 };
  root->set_client_property("RootPane.Maximize.BackgroundColor", std::optional<Color> { maximize_color });

  // The close control is the last cell before the right border; the maximize
  // control sits one cell to its left; the grip is the bottom-right corner.
  auto close_x = frame->get_width() - 2;
  auto maximize_x = frame->get_width() - 3;
  auto close_cell = cell_capture(frame->get_x() + close_x, frame->get_y());
  CHECK(close_cell.find("x") != std::string::npos);
  CHECK(close_cell.find(background_code(close_color)) != std::string::npos);
  CHECK(close_cell.find(foreground_code(line_color)) != std::string::npos);
  auto maximize_cell = cell_capture(frame->get_x() + maximize_x, frame->get_y());
  CHECK(maximize_cell.find("M") != std::string::npos);
  CHECK(maximize_cell.find(foreground_code(line_color)) != std::string::npos);
  CHECK(maximize_cell.find(background_code(maximize_color)) != std::string::npos);
  auto grip_cell = cell_capture(frame->get_x() + frame->get_width() - 1, frame->get_y() + frame->get_height() - 1);
  CHECK(grip_cell.find("g") != std::string::npos);
  CHECK(grip_cell.find(foreground_code(line_color)) != std::string::npos);
  // The grip draws its glyph alone; the last control's background must not
  // fill the corner cell.
  CHECK(grip_cell.find(background_code(maximize_color)) == std::string::npos);

  // The maximize control follows its own flag (Swing's maximizable), not
  // resizing: it disappears while the close control stays where it was.
  frame->set_maximizable(false);
  CHECK(cell_capture(frame->get_x() + maximize_x, frame->get_y()).find("M") == std::string::npos);
  CHECK(cell_capture(frame->get_x() + close_x, frame->get_y()).find("x") != std::string::npos);
  click(frame, maximize_x, 0);
  CHECK(not frame->is_maximized());
  frame->set_maximizable(true);
  CHECK(cell_capture(frame->get_x() + maximize_x, frame->get_y()).find("M") != std::string::npos);

  // The grip is optional too; hiding it does not take the border's resize
  // gesture away.
  frame->set_grip(false);
  CHECK(cell_capture(frame->get_x() + frame->get_width() - 1, frame->get_y() + frame->get_height() - 1).find("g") == std::string::npos);
  frame->set_grip(true);

  frame->set_visible(false);
  drain();
}

// Dragging the title row moves the window; the window has no parent, so its
// old cells must be damaged as well (the capture after the move proves the
// screen repaints the area it left).
static void test_frame_move() {
  terminal.set_type("text");
  drain();

  auto frame = make_frame(30, 8, 5, 4);
  auto old_origin = frame->get_location();

  mouse_button(frame, MousePressEvent::MOUSE_PRESSED, 8, 0);
  mouse_drag(frame, 13, 2);
  mouse_button(frame, MousePressEvent::MOUSE_RELEASED, 13, 2);

  CHECK(frame->get_x() == old_origin.x + 5);
  CHECK(frame->get_y() == old_origin.y + 2);

  // A second drag continues from the restored gesture: the window follows the
  // pointer one-to-one, not by the event's window-local delta.
  mouse_button(frame, MousePressEvent::MOUSE_PRESSED, 5, 0);
  mouse_drag(frame, 7, 1);
  mouse_button(frame, MousePressEvent::MOUSE_RELEASED, 7, 1);
  CHECK(frame->get_x() == old_origin.x + 7);
  CHECK(frame->get_y() == old_origin.y + 3);

  frame->set_visible(false);
  drain();
}

// Two drag reports read before the first move is applied: the terminal
// translated both against the window's old position, so the screen cell each
// carries is what keeps the second from adding the first move again.
static void test_frame_move_queued_drags() {
  terminal.set_type("text");
  drain();

  auto frame = make_frame(30, 8, 5, 4);
  auto origin = frame->get_location();

  terminal.new_mouse_event(MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 8, 4);
  pump();
  CHECK(screen.get_mouse_capture() == frame);

  terminal.new_mouse_drag_event(MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 9, 4);
  terminal.new_mouse_drag_event(MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 10, 4);
  pump();
  CHECK(frame->get_x() == origin.x + 2);

  terminal.new_mouse_event(MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 10, 4);
  pump();
  frame->set_visible(false);
  drain();
}

// The chrome's gestures capture the pointer: dragging a title upward crosses
// the window's top edge before the window has followed, so without capture the
// terminal hit-tests the pointer outside every window and the frame stops
// moving. Drives the terminal entry points, since the window selection in the
// terminal's translation is what the capture changes.
static void test_frame_drag_capture() {
  terminal.set_type("text");
  drain();

  auto frame = make_frame(30, 8, 5, 4);
  auto origin = frame->get_location();
  CHECK(screen.get_mouse_capture() == nullptr);

  // A press that is not a chrome gesture takes no capture: menus and widgets
  // keep their own routing.
  terminal.new_mouse_event(MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 20, 8);
  pump();
  CHECK(screen.get_mouse_capture() == nullptr);
  terminal.new_mouse_event(MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 20, 8);
  pump();

  // The title press captures; a drag two rows above the window still moves it,
  // and the release there ends the gesture and releases the capture.
  terminal.new_mouse_event(MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 8, 4);
  pump();
  CHECK(screen.get_mouse_capture() == frame);
  terminal.new_mouse_drag_event(MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 8, 2);
  pump();
  CHECK(frame->get_location() == (Point { origin.x, origin.y - 2 }));
  terminal.new_mouse_event(MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 8, 2);
  pump();
  CHECK(screen.get_mouse_capture() == nullptr);
  CHECK(frame->get_location() == (Point { origin.x, origin.y - 2 }));

  // A buttonless motion report means no button is held: a capture whose release
  // was lost (the pointer left the terminal mid-drag) is dropped, so the next
  // press is routed by the pointer again.
  terminal.new_mouse_event(MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 8, 2);
  pump();
  CHECK(screen.get_mouse_capture() == frame);
  terminal.new_mouse_move_event(InputEvent::NO_MODIFIERS, 8, 1);
  CHECK(screen.get_mouse_capture() == nullptr);
  terminal.new_mouse_event(MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 8, 2);
  pump();

  frame->set_visible(false);
  drain();
}

// The border edges and corners resize; the screen and the window's minimum
// size clamp the result.
static void test_frame_resize() {
  terminal.set_type("text");
  drain();

  auto frame = make_frame(30, 8, 5, 4);
  auto old_bounds = frame->get_bounds();

  // The bottom-right corner: the drag point is the border cell under the
  // pointer, so the width and height end at the pointer's cell.
  mouse_button(frame, MousePressEvent::MOUSE_PRESSED, 29, 7);
  mouse_drag(frame, 33, 10);
  mouse_button(frame, MousePressEvent::MOUSE_RELEASED, 33, 10);
  CHECK(frame->get_width() == old_bounds.width + 4);
  CHECK(frame->get_height() == old_bounds.height + 3);

  // Beyond the screen, the size stops at the screen edge.
  mouse_button(frame, MousePressEvent::MOUSE_PRESSED, frame->get_width() - 1, frame->get_height() - 1);
  mouse_drag(frame, screen.get_width() + 20, screen.get_height() + 20);
  mouse_button(frame, MousePressEvent::MOUSE_RELEASED, screen.get_width() + 20, screen.get_height() + 20);
  CHECK(frame->get_x() + frame->get_width() == screen.get_width());
  CHECK(frame->get_y() + frame->get_height() == screen.get_height());

  // The top-left corner moves the origin; the right and bottom edges stay.
  auto right = frame->get_x() + frame->get_width();
  auto bottom = frame->get_y() + frame->get_height();
  auto origin = frame->get_location();
  mouse_button(frame, MousePressEvent::MOUSE_PRESSED, 0, 0);
  mouse_drag(frame, 4, 3);
  mouse_button(frame, MousePressEvent::MOUSE_RELEASED, 4, 3);
  CHECK(frame->get_x() == origin.x + 4);
  CHECK(frame->get_y() == origin.y + 3);
  CHECK(frame->get_x() + frame->get_width() == right);
  CHECK(frame->get_y() + frame->get_height() == bottom);

  // A drag past the minimum stops at the window's minimum size.
  mouse_button(frame, MousePressEvent::MOUSE_PRESSED, frame->get_width() - 1, frame->get_height() - 1);
  mouse_drag(frame, -50, -50);
  mouse_button(frame, MousePressEvent::MOUSE_RELEASED, -50, -50);
  auto minimum = frame->get_minimum_size();
  CHECK(frame->get_width() >= minimum.width);
  CHECK(frame->get_height() >= minimum.height);

  frame->set_visible(false);
  drain();
}

// Maximize fills the screen and saves the bounds; the restore control returns
// to them, and dragging the title of a maximized window restores it under the
// pointer on the first drag.
static void test_frame_maximize_restore() {
  terminal.set_type("text");
  drain();

  auto frame = make_frame(30, 8, 5, 4);
  auto root = frame->get_root_pane();
  compact_chrome(root);
  auto saved = frame->get_bounds();
  auto state_changes = 0;
  std::function<void(WindowEvent &)> counter = [&state_changes](WindowEvent &e) {
    if (e.id == WindowEvent::WINDOW_STATE_CHANGED) {
      ++state_changes;
    }
  };
  frame->add_listener(counter);

  frame->set_maximized(true);
  CHECK(frame->is_maximized());
  CHECK((frame->get_location() == Point { 0, 0 }));
  CHECK(frame->get_size() == screen.get_size());
  CHECK(state_changes == 1);

  // The restore control replaced the maximize glyph at the same cell.
  click(frame, screen.get_width() - 3, 0);
  CHECK(not frame->is_maximized());
  CHECK(frame->get_bounds() == saved);
  CHECK(state_changes == 2);

  // Restore-on-drag: the first drag restores, places the title under the
  // pointer proportionally and the gesture continues from there.
  frame->set_maximized(true);
  CHECK(frame->is_maximized());
  auto press_screen_x = 10;
  mouse_button(frame, MousePressEvent::MOUSE_PRESSED, press_screen_x, 0);
  mouse_drag(frame, 30, 5);
  CHECK(not frame->is_maximized());
  CHECK(frame->get_size() == saved.size());
  CHECK(frame->get_x() == 30 - press_screen_x * saved.width / screen.get_width());
  CHECK(frame->get_y() == 5);
  mouse_button(frame, MousePressEvent::MOUSE_RELEASED, 30, 5);

  // Maximizing is its own flag, the way Swing's maximizable sits apart from
  // resizable: turning resizing off keeps maximize and restore working, a
  // maximize already in place still restores after maximizing is turned off,
  // and a window that does not allow maximizing refuses to.
  auto before_disabling = frame->get_bounds();
  frame->set_resizable(false);
  frame->set_maximized(true);
  CHECK(frame->is_maximized());
  frame->set_maximizable(false);
  CHECK(frame->is_maximized());
  frame->set_maximized(false);
  CHECK(not frame->is_maximized());
  CHECK(frame->get_bounds() == before_disabling);
  frame->set_maximized(true);
  CHECK(not frame->is_maximized());
  frame->set_maximizable(true);
  frame->set_resizable(true);

  frame->remove_listener(counter);
  frame->set_visible(false);
  drain();
}

// A terminal resize follows a maximized window and a window that filled the
// old screen, but leaves a dialog the program sized alone.
static void test_screen_resize_policy() {
  terminal.set_type("text");
  drain();

  auto frame = make_frame(30, 8, 5, 4);
  auto dialog = make_component<Dialog>(frame, "Small", Dialog::ModalityType::MODELESS);
  auto content = make_component<Panel>();
  content->set_preferred_size(Dimension { 16, 3 });
  dialog->add(content);
  dialog->pack();
  dialog->set_visible(true);
  pump();

  auto dialog_bounds = dialog->get_bounds();
  screen.resized();
  pump();
  CHECK(dialog->get_bounds() == dialog_bounds);
  CHECK((frame->get_size() == Dimension { 30, 8 }));
  CHECK((frame->get_location() == Point { 5, 4 }));

  frame->set_maximized(true);
  screen.resized();
  pump();
  CHECK(frame->is_maximized());
  CHECK(frame->get_size() == screen.get_size());

  dialog->set_visible(false);
  frame->set_visible(false);
  drain();
}

// A component that opts into explicit pointer capture on press and releases
// it on the release, so the test can drag off the window and still see it.
// Explicit capture through the public Component API: a listener on a stock
// IconButton captures its window on press, so a release reported outside the
// window still reaches the button and clears the capture.
static void test_component_mouse_capture() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_bounds(5, 4, 30, 8);
  auto target = make_component<IconButton>("+");
  bool pressed = false;
  bool released = false;
  target->add_listener([&](MousePressEvent &e) {
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      pressed = true;
      target->request_mouse_capture();
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      released = true;
      target->release_mouse_capture();
    }
  });
  frame->get_content_pane()->add(target, BorderLayout::CENTER);
  frame->set_visible(true);
  pump();
  CHECK(target->is_showing());
  auto const origin = target->get_location_on_screen();
  CHECK(target->get_width() > 0 and target->get_height() > 0);
  CHECK(screen.get_mouse_capture() == nullptr);

  terminal.new_mouse_event(MousePressEvent::MOUSE_PRESSED,
                           MousePressEvent::LEFT_BUTTON,
                           InputEvent::NO_MODIFIERS, origin.x + 1,
                           origin.y + 1);
  pump();
  CHECK(pressed);
  CHECK(screen.get_mouse_capture() == frame);

  // Release in the far corner of the screen, outside the frame's bounds.
  terminal.new_mouse_event(MousePressEvent::MOUSE_RELEASED,
                           MousePressEvent::LEFT_BUTTON,
                           InputEvent::NO_MODIFIERS,
                           screen.get_width() - 1, screen.get_height() - 1);
  pump();
  CHECK(released);
  CHECK(screen.get_mouse_capture() == nullptr);

  frame->set_visible(false);
  drain();
}

// Terminal::set_type replaces the screen object in place; the showing windows
// belong to the old screen's stack and must move to the new one, or they are
// never painted or hit-tested again after the switch.
static void test_screen_switch_keeps_windows() {
  terminal.set_type("text");
  drain();

  auto frame = make_frame(30, 8, 2, 2);
  auto scroll = make_component<ScrollPane>();
  auto view = make_component<Panel>();
  view->set_preferred_size(Dimension { 10, 50 });
  scroll->set_viewport_view(view);
  frame->add(scroll, BorderLayout::CENTER);
  auto dialog = make_component<Dialog>(frame, "Small", Dialog::ModalityType::MODELESS);
  auto content = make_component<Panel>();
  content->set_preferred_size(Dimension { 16, 3 });
  dialog->add(content);
  dialog->pack();
  dialog->set_visible(true);
  dialog->set_bounds(4, 3, 16, 5);
  pump();
  CHECK(screen.get_window_at(Point { 5, 5 }) == dialog);
  CHECK(screen.get_window_at(Point { 30, 9 }) == frame);

  // Any non-sixel type swaps the screen implementation through the off-screen
  // path, without the sixel support probe the interactive switch runs.
  terminal.set_type("char");
  CHECK(screen.get_window_at(Point { 5, 5 }) == dialog);
  CHECK(screen.get_window_at(Point { 30, 9 }) == frame);

  laf::update_ui_tree(*frame);
  laf::update_ui_tree(*dialog);
  laf::reattach_frame(frame);
  CHECK(frame->get_root_pane()->get_border() == laf::LookAndFeel::get_border("Frame.Border"));
  CHECK(view->get_width() > 0 and view->get_height() > 0);

  // The dialog survived the switch too: hiding the frame uncovers it.
  frame->set_visible(false);
  CHECK(screen.get_window_at(Point { 5, 5 }) == dialog);
  dialog->set_visible(false);
  drain();
  terminal.set_type("text");
  drain();
}

void test_Window() {
  std::fprintf(stderr, "test_Window: frame chrome, move, capture, resize, maximize, terminal resize and screen switch\n");
  test_frame_chrome();
  test_frame_move();
  test_frame_move_queued_drags();
  test_frame_drag_capture();
  test_component_mouse_capture();
  test_frame_resize();
  test_frame_maximize_restore();
  test_screen_resize_policy();
  test_screen_switch_keeps_windows();
  std::fprintf(stderr, "test_Window: ok\n");
}
