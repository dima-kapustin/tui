// Tests of SearchField: the trailing clear button's visibility and preferred
// width, clearing by button and by Escape, focus after a clear, and the change
// event carrying the final state.

#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/IconButton.h>
#include <tui++/Screen.h>
#include <tui++/SearchField.h>
#include <tui++/TextField.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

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
  CHECK(not "event queue did not drain");
}

void click(std::shared_ptr<Frame> const &frame, std::shared_ptr<IconButton> const &button) {
  drain_events();
  auto at = button->get_location_on_screen();
  auto local = convert_point_from_screen(at, frame);
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, local.x, local.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, local.x, local.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  // The screen synthesizes the click after the release for the press target.
  screen.post<MouseClickEvent>(button, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, 1, false);
  button->dispatch_event(*screen.get_event_queue().pop());
  drain_events();
}

void press_escape(std::shared_ptr<Frame> const &frame) {
  drain_events();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE, InputEvent::NO_MODIFIERS);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain_events();
}

}

void test_SearchField() {
  std::fprintf(stderr, "test_SearchField: clear button, Escape and the change event\n");

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 6 });
  auto search = make_component<SearchField>(10);
  auto field = search->get_field();
  auto button = search->get_clear_button();
  frame->get_content_pane()->add(search, BorderLayout::NORTH);
  frame->set_visible(true);
  drain_events();

  // Empty: no button, and the box is just the field.
  CHECK(not button->is_visible());
  CHECK(search->get_text().empty());
  auto empty_width = field->get_preferred_size().width;
  CHECK(search->get_preferred_size().width == empty_width);
  CHECK(search->get_preferred_size().height == field->get_preferred_size().height);

  // Text: the button appears and its cell is part of the box's width.
  search->set_text("alpha");
  drain_events();
  CHECK(button->is_visible());
  CHECK(search->get_text() == "alpha");
  CHECK(search->get_preferred_size().width == field->get_preferred_size().width + button->get_preferred_size().width);
  CHECK(button->get_preferred_size().width > 0);

  // The change event fires after the button has followed the text, so a
  // listener sees the final state.
  auto seen = std::vector<std::pair<std::string, bool>> { };
  search->add_listener([&](ChangeEvent &) {
    seen.emplace_back(search->get_text(), button->is_visible());
  });
  search->set_text("beta");
  CHECK(seen.size() == 1);
  CHECK(seen.back().first == "beta");
  CHECK(seen.back().second);

  search->set_text({});
  CHECK(seen.size() == 2);
  CHECK(seen.back().first.empty());
  CHECK(not seen.back().second);
  CHECK(not button->is_visible());
  CHECK(search->get_preferred_size().width == empty_width);

  // The clear button clears and hands the focus back to the field.
  search->set_text("gamma");
  drain_events();
  field->request_focus(FocusEvent::Cause::ACTIVATION);
  drain_events();
  click(frame, button);
  CHECK(search->get_text().empty());
  CHECK(not button->is_visible());
  CHECK(field->is_focus_owner());

  // Escape clears too and leaves the focus where it was.
  search->set_text("delta");
  drain_events();
  field->request_focus(FocusEvent::Cause::ACTIVATION);
  drain_events();
  press_escape(frame);
  CHECK(search->get_text().empty());
  CHECK(field->is_focus_owner());
  CHECK(not button->is_visible());

  frame->set_visible(false);
  drain_events();
  std::fprintf(stderr, "test_SearchField: ok\n");
}
