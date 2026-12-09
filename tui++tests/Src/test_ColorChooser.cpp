// Exercises the ColorChooser: the preview/field/slider surface, the ChangeEvent
// it fires when the color moves, and the accept event a host closes on.
#include <tui++/ColorChooser.h>

#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/Slider.h>
#include <tui++/TextField.h>
#include <tui++/Timer.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

void test_ColorChooser() {
  terminal.set_type("text");

  auto chooser = make_component<ColorChooser>();

  auto changes = 0;
  chooser->add_listener([&changes](ChangeEvent &) {
    ++changes;
  });
  auto accepts = 0;
  chooser->add_listener([&accepts](ActionEvent &e) {
    if (e.action_command == ColorChooser::ACCEPT_COMMAND) {
      ++accepts;
    }
  });

  chooser->set_color(Color { 12, 34, 56 });
  CHECK((chooser->get_color() == Color { 12, 34, 56 }));
  CHECK(changes == 1);
  CHECK(not chooser->get_preferred_size().empty());

  // The pane fires the host's accept event; it is not a color change.
  chooser->accept();
  CHECK(accepts == 1);
  CHECK(changes == 1);

  // The layout is one padded content panel with preview, R, G, B, then the
  // two preset rows.
  CHECK(chooser->get_component_count() == 1);
  auto content = chooser->get_component(0);
  CHECK(content and content->get_component_count() == 6);

  // A channel field edits the color; the slider follows the same value.
  auto red_row = content->get_component(1);
  auto red_field = std::dynamic_pointer_cast<TextField>(red_row->get_component(2));
  auto red_slider = std::dynamic_pointer_cast<Slider>(red_row->get_component(1));
  CHECK(red_field and red_slider);
  red_field->set_text("255");
  CHECK((chooser->get_color() == Color { 255, 34, 56 }));
  CHECK(red_slider->get_value() == 255);

  red_slider->set_value(0);
  CHECK((chooser->get_color() == Color { 0, 34, 56 }));
  CHECK(red_field->get_text() == "0");

  // A double click on a preset picks it and accepts it in one gesture.
  auto preset_row = content->get_component(4);
  CHECK(preset_row and preset_row->get_component_count() == 8);
  auto first = preset_row->get_component(0);
  auto changes_before = changes;
  auto accepts_before = accepts;
  auto click = MouseClickEvent { first, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, 2, false };
  first->dispatch_event(click);
  CHECK((chooser->get_color() == BLACK_COLOR));
  CHECK(changes == changes_before + 1);
  CHECK(accepts == accepts_before + 1);

  // A popup chooser takes the focus so its fields accept the keyboard. A
  // focusable popup activates the frame that owns it; the timer closes it
  // after the popup had its first turn.
  auto frame = make_component<Frame>();
  frame->set_size({ 60, 16 });
  auto owner = make_component<Panel>();
  frame->add(owner);
  frame->set_visible(true);
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }

  auto closer = std::shared_ptr<Timer> { };
  closer = std::make_shared<Timer>(std::chrono::milliseconds { 1 }, [&closer, frame] {
    screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE, InputEvent::NO_MODIFIERS);
    closer->stop();
  });
  closer->start();
  auto picked = ColorChooser::show_popup(owner, Point { 2, 2 }, Color { 10, 20, 30 });
  CHECK(not picked);

  frame->set_visible(false);
}
