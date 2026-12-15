// Exercises the signal wave without audio: the level clamps, states, history
// and growth direction, the bar waveform that grows at eight dots a second and
// then scrolls, the level-driven bar heights and the centered-bar fallback for
// fonts without braille.
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/SignalWave.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/PaintSnapshot.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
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

// The braille dot bits by column and row: the left column is dots 1, 2, 3, 7
// and the right column dots 4, 5, 6, 8.
constexpr std::uint8_t dot_bits[2][4] = {
    { 0x01, 0x02, 0x04, 0x40 },
    { 0x08, 0x10, 0x20, 0x80 },
};

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

// U+2800..U+28FF is E2 A0..A3 80..BF in UTF-8; zero means "not a drawn
// braille cell".
std::uint8_t braille_mask(std::string const &glyph) {
  if (glyph.size() != 3 or
      static_cast<unsigned char>(glyph[0]) != 0xE2) {
    return 0;
  }
  auto const second = static_cast<unsigned char>(glyph[1]);
  auto const third = static_cast<unsigned char>(glyph[2]);
  if (second < 0xA0 or second > 0xA3 or (third & 0xC0) != 0x80) {
    return 0;
  }
  return std::uint8_t(((second - 0xA0) << 6) | (third & 0x3F));
}

// The first and last dot row used by the braille wave; {-1, -1} when no
// braille cell is painted.
std::pair<int, int> braille_rows(util::PaintSnapshot const &snapshot) {
  auto size = snapshot.get_size();
  auto first = -1;
  auto last = -1;
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      auto const mask = braille_mask(snapshot.at(x, y).glyph);
      if (mask == 0) {
        continue;
      }
      for (auto column = 0; column < 2; ++column) {
        for (auto row = 0; row < 4; ++row) {
          if (mask & dot_bits[column][row]) {
            if (first < 0 or row < first) {
              first = row;
            }
            if (row > last) {
              last = row;
            }
          }
        }
      }
    }
  }
  return { first, last };
}

// The first and last text column carrying a braille cell; {-1, -1} when the
// trace is empty.
std::pair<int, int> braille_columns(util::PaintSnapshot const &snapshot) {
  auto size = snapshot.get_size();
  auto first = -1;
  auto last = -1;
  for (auto x = 0; x < size.width; ++x) {
    for (auto y = 0; y < size.height; ++y) {
      if (braille_mask(snapshot.at(x, y).glyph) != 0) {
        if (first < 0) {
          first = x;
        }
        last = x;
        break;
      }
    }
  }
  return { first, last };
}

util::PaintSnapshot::Cell const *
first_braille_cell(util::PaintSnapshot const &snapshot) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      if (braille_mask(snapshot.at(x, y).glyph) != 0) {
        return &snapshot.at(x, y);
      }
    }
  }
  return nullptr;
}

std::pair<int, int> band_rows(util::PaintSnapshot const &snapshot,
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

}

void test_SignalWave() {
  std::fprintf(stderr,
               "test_SignalWave: levels, the bar waveform and the fallback\n");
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
  CHECK(wave->get_direction() == SignalWave::Direction::LEFT_TO_RIGHT);
  wave->set_direction(SignalWave::Direction::RIGHT_TO_LEFT);
  CHECK(wave->get_direction() == SignalWave::Direction::RIGHT_TO_LEFT);
  wave->set_direction(SignalWave::Direction::LEFT_TO_RIGHT);
  CHECK(wave->get_direction() == SignalWave::Direction::LEFT_TO_RIGHT);

  // Each level holds until the next sample, and a time that goes backwards
  // starts a new strip.
  wave->set_level(0.25, 0);
  wave->set_level(0.75, 1);
  CHECK(wave->get_level_at(0.5) == 0.25);
  CHECK(wave->get_level_at(1) == 0.75);
  CHECK(wave->get_level_at(2) == 0.75);
  wave->set_level(0.1, 0);
  CHECK(wave->get_level_at(0.5) == 0.1);

  auto dimension = screen.get_size();
  auto const active =
      laf::LookAndFeel::get<std::optional<Color>>("SignalWave.ActiveColor");
  auto const muted =
      laf::LookAndFeel::get<std::optional<Color>>("SignalWave.MutedColor");
  CHECK(active.has_value());
  CHECK(muted.has_value());

  // Braille is the default style: the bars grow four cells a second at the
  // default eight dots per second, then scroll once they fill the strip.
  {
    auto frame = make_component<Frame>();
    frame->set_size(dimension);
    auto content = frame->get_content_pane();
    content->set_layout(std::make_shared<BorderLayout>());
    auto painted = make_component<SignalWave>();
    content->add(painted, BorderLayout::NORTH);
    frame->set_visible(true);
    drain();

    painted->set_state(SignalWave::State::LIVE);
    painted->set_level(0, 0);
    drain();
    auto snapshot = util::PaintSnapshot::capture(dimension);
    CHECK(first_braille_cell(snapshot) == nullptr);

    painted->set_level(0.5, 0.5);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    auto columns = braille_columns(snapshot);
    CHECK(columns.first >= 0);
    CHECK(columns.second - columns.first == 1);

    painted->set_level(0.5, 2);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    columns = braille_columns(snapshot);
    CHECK(columns.second - columns.first == 7);

    // Fill the strip; each sample's level picks its bar height.
    painted->set_level(0.1, 0);
    painted->set_level(0.1, 200);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    auto rows = braille_rows(snapshot);
    CHECK(rows.first == 1);
    CHECK(rows.second == 2);
    auto const *flat = first_braille_cell(snapshot);
    CHECK(flat != nullptr);
    CHECK(flat->foreground == active);

    painted->set_level(0.4, 0);
    painted->set_level(0.4, 200);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    rows = braille_rows(snapshot);
    CHECK(rows.first == 0);
    CHECK(rows.second == 2);

    painted->set_level(0.8, 0);
    painted->set_level(0.8, 200);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    rows = braille_rows(snapshot);
    CHECK(rows.first == 0);
    CHECK(rows.second == 3);

    painted->set_state(SignalWave::State::MUTED);
    painted->set_level(0, 0);
    painted->set_level(0, 200);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    auto const *quiet = first_braille_cell(snapshot);
    CHECK(quiet != nullptr);
    CHECK(quiet->foreground == muted);
    rows = braille_rows(snapshot);
    CHECK(rows.first == 2);
    CHECK(rows.second == 2);
  }

  // Right-to-left growth: the first bars sit at the right edge; earlier bars
  // move left as new ones arrive on the right.
  {
    auto frame = make_component<Frame>();
    frame->set_size(dimension);
    auto content = frame->get_content_pane();
    content->set_layout(std::make_shared<BorderLayout>());
    auto painted = make_component<SignalWave>();
    painted->set_direction(SignalWave::Direction::RIGHT_TO_LEFT);
    content->add(painted, BorderLayout::NORTH);
    frame->set_visible(true);
    drain();

    auto const origin = painted->get_location_on_screen();
    painted->set_state(SignalWave::State::LIVE);
    painted->set_level(0, 0);
    drain();
    auto snapshot = util::PaintSnapshot::capture(dimension);
    CHECK(first_braille_cell(snapshot) == nullptr);

    painted->set_level(0.5, 0.5);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    auto columns = braille_columns(snapshot);
    CHECK(columns.first >= 0);
    CHECK(columns.second - columns.first == 1);
    CHECK(columns.second == origin.x + painted->get_width() - 1);

    painted->set_level(0.5, 2);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    columns = braille_columns(snapshot);
    CHECK(columns.second - columns.first == 7);
    CHECK(columns.second == origin.x + painted->get_width() - 1);

    // Once full, the bars span the whole width and each level sets its height.
    painted->set_level(0.8, 0);
    painted->set_level(0.8, 200);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    auto rows = braille_rows(snapshot);
    CHECK(rows.first == 0);
    CHECK(rows.second == 3);
    columns = braille_columns(snapshot);
    CHECK(columns.first >= 0);
    CHECK(columns.second - columns.first == painted->get_width() - 1);

    frame->set_visible(false);
    drain();
  }

  // The cell-band fallback for fonts without braille.
  laf::LookAndFeel::put("SignalWave.Style", std::string("CELLS"));
  {
    auto frame = make_component<Frame>();
    frame->set_size(dimension);
    auto content = frame->get_content_pane();
    content->set_layout(std::make_shared<BorderLayout>());
    auto painted = make_component<SignalWave>();
    content->add(painted, BorderLayout::NORTH);
    frame->set_visible(true);
    drain();

    painted->set_state(SignalWave::State::LIVE);
    painted->set_level(0, 0);
    painted->set_level(0, 200);
    drain();
    auto snapshot = util::PaintSnapshot::capture(dimension);
    auto rows = band_rows(snapshot, *active);
    CHECK(rows.first >= 0);
    CHECK(rows.first == rows.second);

    painted->set_level(1, 0);
    painted->set_level(1, 200);
    drain();
    snapshot = util::PaintSnapshot::capture(dimension);
    rows = band_rows(snapshot, *active);
    CHECK(rows.first >= 0);
    CHECK(rows.second - rows.first >= 4);
  }

  // Restore the built-in theme for the tests that follow.
  laf->load_theme({});

  std::fprintf(stderr, "test_SignalWave: ok\n");
}
