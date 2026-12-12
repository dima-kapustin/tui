// Exercises the LevelBar's level, orientation and theme defaults. The bar is
// a meter, so there is no interaction to drive: the level and the preferred
// size are the observable state.
#include <tui++/audio/LevelBar.h>

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

static void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

void test_LevelBar() {
  terminal.set_type("text");
  drain();

  auto bar = make_component<LevelBar>();
  CHECK(bar->get_orientation() == Orientation::HORIZONTAL);
  CHECK(bar->get_level() == 0);
  bar->set_level(0.5);
  CHECK(bar->get_level() == 0.5);
  bar->set_level(-1.0);
  CHECK(bar->get_level() == 0.0);
  bar->set_level(2.0);
  CHECK(bar->get_level() == 1.0);

  // A bare theme still carries both colors: the UI installs them.
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("LevelBar.TrackColor")
            .has_value());
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("LevelBar.LevelColor")
            .has_value());

  auto frame = make_component<Frame>();
  frame->set_size({40, 6});
  frame->add(bar);
  frame->set_visible(true);
  drain();

  CHECK(not bar->get_preferred_size().empty());
  CHECK(bar->get_width() > 0 and bar->get_height() > 0);

  auto const horizontal = bar->get_preferred_size();
  bar->set_orientation(Orientation::VERTICAL);
  frame->validate();
  drain();
  CHECK(bar->get_orientation() == Orientation::VERTICAL);
  auto const vertical = bar->get_preferred_size();
  CHECK(not vertical.empty());
  CHECK(vertical.width < horizontal.width);
  CHECK(vertical.height > horizontal.height);

  bar->set_orientation(Orientation::HORIZONTAL);
  frame->validate();
  drain();
  CHECK(bar->get_orientation() == Orientation::HORIZONTAL);

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_LevelBar: ok\n");
}
