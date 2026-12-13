// Exercises the signal wave without audio: the level clamps and states, and a
// headless text paint that pins the flat line at silence, the full-height wave
// at level one, and the state color.
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/SignalWave.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/PaintSnapshot.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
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

bool is_block(std::string const &glyph) {
  static auto const blocks = std::string_view {
      "\xE2\x96\x81\xE2\x96\x82\xE2\x96\x83\xE2\x96\x84"
      "\xE2\x96\x85\xE2\x96\x86\xE2\x96\x87\xE2\x96\x88"
  };
  return glyph.size() == 3 and blocks.find(glyph) != std::string_view::npos;
}

// The first and last row carrying a wave glyph; {-1, -1} when the strip is
// empty.
std::pair<int, int> block_rows(util::PaintSnapshot const &snapshot) {
  auto size = snapshot.get_size();
  auto first = -1;
  auto last = -1;
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      if (is_block(snapshot.at(x, y).glyph)) {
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
first_block(util::PaintSnapshot const &snapshot) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      if (is_block(snapshot.at(x, y).glyph)) {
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

  // Silence is one row of glyphs on the centre line, in the LIVE color.
  painted->set_state(SignalWave::State::LIVE);
  painted->set_level(0, 0);
  drain();
  auto snapshot = util::PaintSnapshot::capture(dimension);
  auto rows = block_rows(snapshot);
  CHECK(rows.first >= 0);
  CHECK(rows.first == rows.second);
  auto const *flat = first_block(snapshot);
  CHECK(flat != nullptr);
  CHECK(flat->foreground == active);

  // A full level spans the three-row strip.
  painted->set_level(1, 0);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  rows = block_rows(snapshot);
  CHECK(rows.first >= 0);
  CHECK(rows.second - rows.first >= 2);

  // The muted color follows the state even at silence.
  painted->set_state(SignalWave::State::MUTED);
  painted->set_level(0, 0);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  auto const *quiet = first_block(snapshot);
  CHECK(quiet != nullptr);
  CHECK(quiet->foreground == muted);

  std::fprintf(stderr, "test_SignalWave: ok\n");
}
