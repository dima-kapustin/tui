// Exercises the signal wave without audio: the level clamps and states, and a
// headless text paint that pins the one-row centre line at silence, the
// full-height band at level one, and the state colors. The text delegate fills
// cells, so the checks read the cell background rather than a glyph.
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/SignalWave.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/PaintSnapshot.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <utility>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

// The first and last row carrying a wave-colored cell; {-1, -1} when the
// strip is empty.
std::pair<int, int> wave_rows(util::PaintSnapshot const &snapshot,
                              Color const &color) {
  auto size = snapshot.get_size();
  auto first = -1;
  auto last = -1;
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      if (snapshot.at(x, y).background == color) {
        if (first < 0) {
          first = y;
        }
        last = y;
        break;
      }
    }
  }
  return { first, last };
}

util::PaintSnapshot::Cell const *
first_wave_cell(util::PaintSnapshot const &snapshot, Color const &color) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      if (snapshot.at(x, y).background == color) {
        return &snapshot.at(x, y);
      }
    }
  }
  return nullptr;
}

}

void test_SignalWave() {
  std::fprintf(stderr, "test_SignalWave: levels, states and the painted wave\n");
  auto laf = screen.get_look_and_feel();
  laf->load_theme({});

  auto wave = make_component<SignalWave>();
  CHECK(wave->get_state() == SignalWave::State::IDLE);
  CHECK(wave->get_level() == 0);
  wave->set_level(-1.0, 0.0);
  CHECK(wave->get_level() == 0.0);
  wave->set_level(2.0, 0.0);
  CHECK(wave->get_level() == 1.0);
  wave->set_state(SignalWave::State::MUTED);
  CHECK(wave->get_state() == SignalWave::State::MUTED);

  auto dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dimension);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto painted = make_component<SignalWave>();
  content->add(painted, BorderLayout::NORTH);
  frame->set_visible(true);
  drain();

  auto const active =
      laf::LookAndFeel::get<std::optional<Color>>("SignalWave.ActiveColor");
  auto const muted =
      laf::LookAndFeel::get<std::optional<Color>>("SignalWave.MutedColor");
  CHECK(active.has_value());
  CHECK(muted.has_value());

  // Silence is one row on the centre line, in the LIVE color.
  painted->set_state(SignalWave::State::LIVE);
  painted->set_level(0, 0);
  drain();
  auto snapshot = util::PaintSnapshot::capture(dimension);
  auto rows = wave_rows(snapshot, *active);
  CHECK(rows.first >= 0);
  CHECK(rows.first == rows.second);
  auto const *flat = first_wave_cell(snapshot, *active);
  CHECK(flat != nullptr);

  // A full level fills a band that spans the whole strip.
  painted->set_level(1, 0);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  rows = wave_rows(snapshot, *active);
  CHECK(rows.first >= 0);
  CHECK(rows.second - rows.first >= 4);

  // The muted color follows the state even at silence.
  painted->set_state(SignalWave::State::MUTED);
  painted->set_level(0, 0);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  auto const *quiet = first_wave_cell(snapshot, *muted);
  CHECK(quiet != nullptr);

  std::fprintf(stderr, "test_SignalWave: ok\n");
}
