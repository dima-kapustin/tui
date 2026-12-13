// Exercises VideoView without a file: the default state, and the destructor.
// The destructor used to call close(), whose set_image(nullptr) repainted
// through shared_from_this() while the last owner was already releasing the
// object -- a bad_weak_ptr thrown from the noexcept destructor, which aborts.
// Releasing the last owner here must simply return.
#include <tui++/Component.h>
#include <tui++/video/VideoView.h>

#include <cstdio>
#include <cstdlib>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

void test_VideoView() {
  std::fprintf(stderr, "test_VideoView: device-less defaults and destruction\n");

  {
    auto view = make_component<VideoView>();
    CHECK(view->get_state() == VideoView::State::CLOSED);
  }

  std::fprintf(stderr, "test_VideoView: ok\n");
}
