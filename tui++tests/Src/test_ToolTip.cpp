// Exercises the tooltips: the ToolTip delegate's multi-line measure and theme
// defaults, the mouse-transparent popup window, and the ToolTipManager's show
// delay, dismissal and clearing of the text.
#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/PopupWindow.h>
#include <tui++/Screen.h>
#include <tui++/Shadow.h>
#include <tui++/TextMetrics.h>
#include <tui++/ToolTip.h>
#include <tui++/ToolTipManager.h>
#include <tui++/Window.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/event/InvocationEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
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

namespace {

// The frame's face and the SGR the text screen emits for a cell painted on a
// color: a shadow is a blend of the two, unmistakable in the emitted stream.
constexpr auto FRAME_COLOR = Color { 0, 200, 0 };

std::string background_code(Color const &color) {
  return "\x1b[48;2;" + std::to_string(int(color.red())) + ';' + std::to_string(int(color.green())) + ';' + std::to_string(int(color.blue())) + 'm';
}

Color shaded(Color const &base, Shadow const &shadow) {
  auto blend = [&](uint8_t from, uint8_t to) {
    return uint8_t(std::lround(from * (1 - shadow.opacity) + to * shadow.opacity));
  };
  return Color { blend(base.red(), shadow.color.red()), blend(base.green(), shadow.color.green()), blend(base.blue(), shadow.color.blue()) };
}

// Pops and dispatches the queued repaint invocations, so the frames this test
// shows are actually painted (the tests drive the dispatch by hand).
void pump() {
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
  assert(!"event queue did not drain");
}

void mouse_over(std::shared_ptr<Component> const &c, MouseOverEvent::Type type, Point const &screen_point) {
  auto local = convert_point_from_screen(screen_point, c);
  c->dispatch_event<MouseOverEvent>(type, InputEvent::NO_MODIFIERS, local.x, local.y);
}

void mouse_press(std::shared_ptr<Component> const &c, Point const &screen_point) {
  auto local = convert_point_from_screen(screen_point, c);
  c->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, local.x, local.y, false);
}

// Posts a real mouse move to the frame, the way the terminal does: the
// window's dispatcher retargets it and synthesizes the enter/exit events.
void move_pointer(std::shared_ptr<Frame> const &frame, Point const &screen_point) {
  auto local = convert_point_from_screen(screen_point, frame);
  screen.post<MouseMoveEvent>(frame, InputEvent::NO_MODIFIERS, local.x, local.y);
  frame->dispatch_event(*screen.get_event_queue().pop());
}

}

void test_ToolTip() {
  std::fprintf(stderr, "test_ToolTip: multiline tips, mouse transparency, show and dismiss\n");

  terminal.set_type("text");
  screen.get_look_and_feel()->load_theme({ });

  // ---- the ToolTip component measures its lines ----
  auto tip = make_component<ToolTip>();
  tip->set_tip_text("Save\nAs");
  auto metrics = screen.get_text_metrics();
  auto margin = laf::LookAndFeel::get<Insets>("ToolTip.Margin", Insets { 0, 1, 0, 1 });
  auto insets = tip->get_insets();
  auto size = tip->get_preferred_size();
  CHECK(size.width == metrics->get_width("Save\nAs") + margin.left + margin.right + insets.left + insets.right);
  CHECK(size.height == 2 * metrics->get_line_height() + margin.top + margin.bottom + insets.top + insets.bottom);
  CHECK(tip->get_border());
  CHECK((tip->get_background_color() == laf::LookAndFeel::get<std::optional<Color>>("ToolTip.BackgroundColor")));

  // ---- a mouse-transparent window passes the hit test to the window below ----
  auto dim = screen.get_size();
  CHECK(dim.width > 24 and dim.height > 8);

  auto frame = make_component<Frame>();
  frame->set_size(dim);
  frame->set_background_color(FRAME_COLOR);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto button = make_component<Button>("Tip");
  button->set_shadow(std::nullopt); // isolate the tooltip's shadow
  button->set_tool_tip_text("Save\nAs");
  content->add(button, BorderLayout::NORTH);

  // A plain panel with no UI listener of its own: its tooltip listener is what
  // makes it a hover target.
  auto panel = make_component<Panel>();
  panel->set_preferred_size(Dimension { 12, 1 });
  panel->set_tool_tip_text("Panel tip");
  content->add(panel, BorderLayout::SOUTH);
  frame->set_visible(true);
  pump();

  auto popup = make_component<PopupWindow>(frame);
  auto popup_content = make_component<Panel>();
  popup_content->set_preferred_size(Dimension { 6, 3 });
  popup->add(popup_content, BorderLayout::CENTER);
  popup->set_location(2, 2);
  popup->set_visible(true);
  pump();
  CHECK(screen.get_window_at(3, 3) == std::static_pointer_cast<Window>(popup));
  popup->set_mouse_transparent(true);
  CHECK(screen.get_window_at(3, 3) == std::static_pointer_cast<Window>(frame));
  popup->set_visible(false);
  pump();

  // ---- the manager shows a tip after the delay and hides it again ----
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto take = [&] {
    auto bytes = capture.str();
    capture.str({ });
    return bytes;
  };
  auto probe_cell = [&](int x, int y) {
    dynamic_cast<TextScreen&>(screen).clear();
    capture.str({ });
    screen.add_damage(Rectangle { x, y, 1, 1 });
    screen.repaint_damaged();
    return take();
  };

  ToolTipManager::set_initial_delay(std::chrono::milliseconds { 0 });
  auto at = button->get_location_on_screen();
  (void) take();

  // A real mouse move through the window dispatcher synthesizes the enter
  // event the manager listens for.
  move_pointer(frame, at);
  screen.run_pending_timers();
  pump();
  auto shown = take();
  CHECK(shown.find("Save") != std::string::npos);
  CHECK(shown.find("As") != std::string::npos);

  // The tip window takes the dedicated shadow key and stays transparent to
  // the pointer.
  auto tip_window = ToolTipManager::single->get_tool_tip_window();
  CHECK(tip_window);
  CHECK(tip_window->is_mouse_transparent());
  auto tool_tip_shadow = laf::LookAndFeel::get<std::optional<Shadow>>("ToolTip.Shadow");
  CHECK(tool_tip_shadow.has_value());
  CHECK(tip_window->get_shadow() == tool_tip_shadow);

  // The right rim outside the tip is the frame's face shaded by the shadow.
  auto tip_bounds = tip_window->get_bounds();
  auto shaded_code = background_code(shaded(FRAME_COLOR, *tool_tip_shadow));
  auto probe = probe_cell(tip_bounds.right() + 1, tip_bounds.y + tool_tip_shadow->offset.y + tip_bounds.height / 2);
  CHECK(probe.find(shaded_code) != std::string::npos);

  // The tip's own window is under the text but transparent to the pointer:
  // the point inside it still resolves to the frame.
  auto offset = Point { metrics->get_char_width(U'M'), metrics->get_line_height() };
  CHECK(screen.get_window_at(at.x + offset.x + 1, at.y + offset.y + 1) == std::static_pointer_cast<Window>(frame));

  move_pointer(frame, Point { at.x, at.y + button->get_height() + 1 });
  pump();
  CHECK(take().find("Save") == std::string::npos);
  CHECK(not ToolTipManager::single->get_tool_tip_window());

  // A panel with no mouse listener of its own becomes a hover target as soon
  // as it has tooltip text.
  auto panel_at = panel->get_location_on_screen();
  move_pointer(frame, panel_at);
  screen.run_pending_timers();
  pump();
  CHECK(take().find("Panel tip") != std::string::npos);

  // The panel sits on the bottom row: the tip flips above the pointer, and
  // the shadow lies below the window, so the whole cast box -- window plus
  // shadow -- must end at the pointer row, not run into it.
  auto panel_tip = ToolTipManager::single->get_tool_tip_window();
  CHECK(panel_tip);
  CHECK(panel_tip->get_shadow());
  auto panel_cast = panel_tip->get_bounds_with_shadow();
  CHECK(panel_cast.bottom() <= panel_at.y);
  CHECK(panel_cast.x >= 0 and panel_cast.y >= 0);
  CHECK(panel_cast.right() <= screen.get_width() and panel_cast.bottom() <= screen.get_height());

  move_pointer(frame, Point { panel_at.x, panel_at.y - 1 });
  pump();
  CHECK(take().find("Panel tip") == std::string::npos);

  // The direct enter/exit path is the manager's own listener; the press hides
  // a shown tip.
  mouse_over(button, MouseOverEvent::MOUSE_ENTERED, at);
  screen.run_pending_timers();
  pump();
  CHECK(take().find("Save") != std::string::npos);

  mouse_over(button, MouseOverEvent::MOUSE_EXITED, at);
  pump();
  CHECK(take().find("Save") == std::string::npos);

  // A press dismisses the tip (and still reaches the button).
  mouse_over(button, MouseOverEvent::MOUSE_ENTERED, at);
  screen.run_pending_timers();
  pump();
  (void) take();
  mouse_press(button, at);
  pump();
  CHECK(take().find("Save") == std::string::npos);

  // An empty text unregisters the component: nothing is shown on the next
  // hover.
  button->set_tool_tip_text("");
  mouse_over(button, MouseOverEvent::MOUSE_ENTERED, at);
  screen.run_pending_timers();
  pump();
  CHECK(take().find("Save") == std::string::npos);

  ToolTipManager::set_initial_delay(std::chrono::milliseconds { 750 });
  frame->set_visible(false);
  pump();
  std::cout.rdbuf(old_cout);
  std::fprintf(stderr, "test_ToolTip: ok (multi-line measure, transparent window, show and dismiss)\n");
}
