// Exercises the ImageView: the UI delegate paints the image and forwards the
// pan, zoom and fit keys, and the view keeps working across a live UI
// reinstall.
#include <tui++/Frame.h>
#include <tui++/Image.h>
#include <tui++/ImageView.h>
#include <tui++/Screen.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/ImageViewUI.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/PaintSnapshot.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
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

class ProbeView: public ImageView {
public:
  using ImageView::get_image_bounds;
};

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
}

}

void test_ImageView() {
  std::fprintf(stderr, "test_ImageView: image paint, navigation keys and live UI reinstall\n");
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 12 });
  auto view = make_component<ProbeView>();
  frame->get_content_pane()->add(view);
  frame->set_visible(true);
  frame->validate();
  drain();

  CHECK(view->get_ui());
  CHECK(view->get_width() > 0 and view->get_height() > 0);

  // The image is painted inside its fitted rectangle.
  auto pixels = std::vector<std::uint8_t> {
    255, 0, 0, 255,
    0, 255, 0, 255,
    0, 0, 255, 255,
    255, 255, 255, 255,
  };
  auto image = Image::from_rgba(2, 2, pixels);
  auto before = util::PaintSnapshot::capture(screen.get_size());
  view->set_image(image);
  frame->validate();
  drain();
  auto bounds = view->get_image_bounds();
  CHECK(not bounds.empty());
  auto after = util::PaintSnapshot::capture(screen.get_size());
  auto origin = convert_point_to_screen(0, 0, view);
  auto changed = false;
  for (auto y = origin.y + bounds.y; y < origin.y + bounds.y + bounds.height; ++y) {
    for (auto x = origin.x + bounds.x; x < origin.x + bounds.x + bounds.width; ++x) {
      if (after.at(x, y) != before.at(x, y)) {
        changed = true;
      }
    }
  }
  CHECK(changed);

  // The arrows pan, +/- zoom and Home fits, through the window key forwarder
  // while the view holds the focus.
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(view->is_focus_owner());
  auto const step = std::max(1, std::min(view->get_width(), view->get_height()) / 8);
  auto const panned = view->get_image_bounds();
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(view->get_image_bounds().x == panned.x + step);
  dispatch_key(frame, KeyEvent::VK_DOWN);
  CHECK(view->get_image_bounds().y == panned.y + step);
  dispatch_key(frame, KeyEvent::VK_PLUS);
  CHECK(view->get_zoom() > 1.0);
  dispatch_key(frame, KeyEvent::VK_HOME);
  CHECK(view->get_zoom() == 1.0);
  CHECK(view->get_image_bounds().x == panned.x and view->get_image_bounds().y == panned.y);

  // A live reinstall reattaches the forwarder: the keys still pan.
  laf::update_ui_tree(*view);
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK(view->get_image_bounds().x == panned.x - step);

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_ImageView: ok\n");
}
