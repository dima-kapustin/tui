// Exercises VideoView without a file: the default state, and the destructor.
// The destructor used to call close(), whose set_image(nullptr) repainted
// through shared_from_this() while the last owner was already releasing the
// object -- a bad_weak_ptr thrown from the noexcept destructor, which aborts.
// Releasing the last owner here must simply return.
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/video/VideoView.h>
#include <tui++/video/VideoViewUI.h>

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

void test_VideoView() {
  std::fprintf(stderr, "test_VideoView: device-less defaults, keys and destruction\n");

  {
    auto view = make_component<VideoView>();
    CHECK(view->get_state() == VideoView::State::CLOSED);
  }

  // The video keys are the VideoViewUI delegate's; a live reinstall keeps them
  // and the ImageView navigation keys working while the view holds the focus.
  terminal.set_type("text");
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  auto frame = make_component<Frame>();
  frame->set_size({ 40, 12 });
  auto view = make_component<VideoView>();
  frame->get_content_pane()->add(view);
  frame->set_visible(true);
  frame->validate();
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  CHECK(std::dynamic_pointer_cast<laf::VideoViewUI>(view->get_ui()));
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  CHECK(view->is_focus_owner());
  auto dispatch_key = [&frame](KeyEvent::KeyCode code) {
    while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    }
    screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
    frame->dispatch_event(*screen.get_event_queue().pop());
    while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    }
  };
  dispatch_key(KeyEvent::VK_L);
  CHECK(view->is_looping());
  laf::update_ui_tree(*view);
  dispatch_key(KeyEvent::VK_L);
  CHECK(not view->is_looping());
  dispatch_key(KeyEvent::VK_PLUS);
  CHECK(view->get_zoom() > 1.0);
  frame->set_visible(false);
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }

  std::fprintf(stderr, "test_VideoView: ok\n");
}
