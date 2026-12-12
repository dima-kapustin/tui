// Exercises the Slider: the model range, the keyboard and pointer gestures,
// the thumb geometry and the theme colors it draws with.
#include <tui++/Slider.h>

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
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

static void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

static void press_key(std::shared_ptr<Window> const &window, KeyEvent::KeyCode code) {
  screen.post<KeyEvent>(window, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  window->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

void test_Slider() {
  terminal.set_type("text");
  drain();

  auto slider = make_component<Slider>(0, 255);
  CHECK(slider->get_model()->get_minimum() == 0);
  CHECK(slider->get_model()->get_maximum() == 255);
  CHECK(slider->get_value() == 0);
  slider->set_value(128);
  CHECK(slider->get_value() == 128);
  slider->set_value(-4);
  CHECK(slider->get_value() == 0);
  slider->set_value(999);
  CHECK(slider->get_value() == 255);

  // The slider's face comes from the theme; both colors are installed by its
  // UI, so a bare theme still has them.
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("Slider.TrackColor").has_value());
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("Slider.ThumbColor").has_value());

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 6 });
  frame->add(slider);
  frame->set_visible(true);
  drain();

  CHECK(not slider->get_preferred_size().empty());
  auto thumb = slider->get_thumb_rect();
  CHECK(thumb.width > 0 and thumb.height > 0);

  // The keyboard needs the focus; the slider forwards its window's keys while
  // it holds it.
  slider->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(slider->is_focus_owner());
  slider->set_value(0);
  press_key(frame, KeyEvent::VK_RIGHT);
  CHECK(slider->get_value() == 1);
  press_key(frame, KeyEvent::VK_PAGE_UP);
  CHECK(slider->get_value() == 11);
  press_key(frame, KeyEvent::VK_END);
  CHECK(slider->get_value() == 255);
  press_key(frame, KeyEvent::VK_HOME);
  CHECK(slider->get_value() == 0);

  // The pointer: a press on the track moves the thumb there, the drag follows
  // it and the release ends the gesture.
  auto origin = convert_point_from_screen(slider->get_location_on_screen(), frame);
  auto width = slider->get_width();
  auto middle = Point { origin.x + width / 2, origin.y + slider->get_height() / 2 };
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON,
                               InputEvent::LEFT_BUTTON_DOWN, middle.x, middle.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
  CHECK(slider->get_value() > 100 and slider->get_value() < 155);

  auto right = Point { origin.x + width - 1, middle.y };
  screen.post<MouseDragEvent>(frame, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, right.x, right.y);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
  CHECK(slider->get_value() == 255);

  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON,
                               InputEvent::NO_MODIFIERS, right.x, right.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
  CHECK(slider->get_value() == 255);

  // A cell-by-cell drag moves the thumb by at most one cell: the pointer's
  // value and the thumb's offset round the same way, so the round trip cannot
  // skip a cell at a boundary.
  {
    auto left = Point { origin.x, middle.y };
    screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON,
                                 InputEvent::LEFT_BUTTON_DOWN, left.x, left.y, false);
    frame->dispatch_event(*screen.get_event_queue().pop());
    drain();
    auto previous = slider->get_thumb_rect().x;
    CHECK(previous == 0);
    for (auto x = 1; x < width; ++x) {
      screen.post<MouseDragEvent>(frame, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, origin.x + x, middle.y);
      frame->dispatch_event(*screen.get_event_queue().pop());
      drain();
      auto offset = slider->get_thumb_rect().x;
      CHECK(offset >= previous);
      CHECK(offset - previous <= 1);
      previous = offset;
    }
    CHECK(previous == slider->get_width() - 1);
    screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON,
                                 InputEvent::NO_MODIFIERS, origin.x + width - 1, middle.y, false);
    frame->dispatch_event(*screen.get_event_queue().pop());
    drain();
  }

  // The same slider vertical: the thumb travels the height, the pointer maps
  // the top to the maximum and the bottom to the minimum, and the keys follow
  // the axis.
  slider->set_orientation(Orientation::VERTICAL);
  slider->set_value(0);
  frame->validate();
  drain();
  CHECK(slider->get_orientation() == Orientation::VERTICAL);
  CHECK(not slider->get_preferred_size().empty());
  auto vertical_thumb = slider->get_thumb_rect();
  CHECK(vertical_thumb.width > 0 and vertical_thumb.height > 0);
  CHECK(vertical_thumb.y + vertical_thumb.height == slider->get_height());

  auto vertical_origin = convert_point_from_screen(slider->get_location_on_screen(), frame);
  auto const center_x = vertical_origin.x + slider->get_width() / 2;
  auto const top_y = vertical_origin.y;
  auto const bottom_y = vertical_origin.y + slider->get_height() - 1;

  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON,
                               InputEvent::LEFT_BUTTON_DOWN, center_x, top_y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
  CHECK(slider->get_value() == 255);
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON,
                               InputEvent::NO_MODIFIERS, center_x, top_y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();

  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON,
                               InputEvent::LEFT_BUTTON_DOWN, center_x, bottom_y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
  CHECK(slider->get_value() == 0);
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON,
                               InputEvent::NO_MODIFIERS, center_x, bottom_y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();

  slider->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  press_key(frame, KeyEvent::VK_UP);
  CHECK(slider->get_value() == 1);
  press_key(frame, KeyEvent::VK_DOWN);
  CHECK(slider->get_value() == 0);

  frame->set_visible(false);
  drain();
}
