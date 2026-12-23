// Exercises the ProgressBar: the model range and fraction, the string, the
// painted fill and text on the text screen, the orientation and preferred
// size, the indeterminate timer and the theme defaults.
#include <tui++/ProgressBar.h>

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/PaintSnapshot.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

}

void test_ProgressBar() {
  terminal.set_type("text");
  drain();

  auto bar = make_component<ProgressBar>(Orientation::HORIZONTAL, 10, 20);
  CHECK(bar->get_orientation() == Orientation::HORIZONTAL);
  CHECK(bar->get_minimum() == 10);
  CHECK(bar->get_maximum() == 20);
  CHECK(bar->get_value() == 10);
  CHECK(bar->get_percent_complete() == 0.0);
  CHECK(bar->get_string() == "0%");
  CHECK(not bar->is_string_painted());
  CHECK(not bar->is_indeterminate());
  bar->set_value(15);
  CHECK(bar->get_value() == 15);
  CHECK(bar->get_percent_complete() == 0.5);
  CHECK(bar->get_string() == "50%");
  bar->set_value(-5);
  CHECK(bar->get_value() == 10);
  bar->set_value(500);
  CHECK(bar->get_value() == 20);
  CHECK(bar->get_string() == "100%");
  bar->set_maximum(30);
  bar->set_value(40);
  CHECK(bar->get_value() == 30);
  bar->set_minimum(20);
  CHECK(bar->get_value() == 30);
  CHECK(bar->get_percent_complete() == 1.0);
  // A zero range has nothing left to complete.
  bar->set_value(20);
  bar->set_maximum(20);
  CHECK(bar->get_percent_complete() == 1.0);

  bar->set_minimum(0);
  bar->set_maximum(100);
  bar->set_value(50);
  CHECK(bar->get_string() == "50%");
  bar->set_string("Loading");
  CHECK(bar->get_string() == "Loading");
  bar->set_string("a\nb");
  CHECK(bar->get_string() == "a b");
  bar->set_string("");
  CHECK(bar->get_string() == "50%");

  // A bare theme still carries the four keys: the UI installs the two colors
  // and the delegate reads the string colors.
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.TrackColor").has_value());
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.FillColor").has_value());
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.TextColor").has_value());
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.FilledTextColor").has_value());
  auto const track = laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.TrackColor").value();
  auto const fill = laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.FillColor").value();
  auto const text_color = laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.TextColor").value();
  auto const filled_text_color = laf::LookAndFeel::get<std::optional<Color>>("ProgressBar.FilledTextColor").value();

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 8 });
  frame->add(bar);
  frame->set_visible(true);
  drain();

  CHECK(not bar->get_preferred_size().empty());
  CHECK(bar->get_width() > 0 and bar->get_height() > 0);
  auto const horizontal = bar->get_preferred_size();
  CHECK(horizontal.width > horizontal.height);

  // The determinate fill starts at the left edge and covers the rounded
  // fraction of the bar's width; the string is centered, and the glyph cells
  // over the fill take the filled text color while the rest takes the text
  // color.
  bar->set_string_painted(true);
  drain();
  auto const metrics = screen.get_text_metrics();
  auto const width = bar->get_width();
  auto const height = bar->get_height();
  auto const origin = bar->get_location_on_screen();
  auto snapshot = util::PaintSnapshot::capture(screen.get_size());
  auto const filled = int(std::lround(0.5 * double(width)));
  for (auto x = 0; x < width; ++x) {
    CHECK(snapshot.at(origin.x + x, origin.y).background == (x < filled ? fill : track));
  }

  auto const text = bar->get_string();
  CHECK(text == "50%");
  auto const text_width = metrics->get_width(text);
  auto const text_x = origin.x + (width - text_width) / 2;
  auto const text_y = origin.y + (height - metrics->get_line_height()) / 2;
  for (auto i = 0; i < text_width; ++i) {
    auto const &cell = snapshot.at(text_x + i, text_y);
    CHECK(cell.glyph == std::string(1, text[std::size_t(i)]));
    auto const over_fill = (text_x - origin.x + i) < filled;
    CHECK(cell.foreground == (over_fill ? filled_text_color : text_color));
    CHECK(cell.background == (over_fill ? fill : track));
  }

  // A live UI reinstall keeps the model listener: a value change repaints
  // the bar through the new delegate.
  laf::update_ui_tree(*bar);
  drain();
  bar->set_value(75);
  drain();
  snapshot = util::PaintSnapshot::capture(screen.get_size());
  auto const filled_75 = int(std::lround(0.75 * double(width)));
  CHECK(snapshot.at(origin.x + filled_75 - 1, origin.y).background == fill);
  CHECK(snapshot.at(origin.x + filled_75, origin.y).background == track);
  bar->set_value(50);
  drain();

  // Vertical: the preferred size turns tall, the fill starts at the bottom
  // edge and no string is painted.
  bar->set_string_painted(false);
  bar->set_orientation(Orientation::VERTICAL);
  frame->validate();
  drain();
  CHECK(bar->get_orientation() == Orientation::VERTICAL);
  auto const vertical = bar->get_preferred_size();
  CHECK(not vertical.empty());
  CHECK(vertical.width < horizontal.width);
  CHECK(vertical.height > horizontal.height);

  auto const vertical_width = bar->get_width();
  auto const vertical_height = bar->get_height();
  auto const vertical_origin = bar->get_location_on_screen();
  snapshot = util::PaintSnapshot::capture(screen.get_size());
  auto const filled_height = int(std::lround(0.5 * double(vertical_height)));
  for (auto y = 0; y < vertical_height; ++y) {
    CHECK(snapshot.at(vertical_origin.x, vertical_origin.y + y).background ==
        (y >= vertical_height - filled_height ? fill : track));
  }

  // Indeterminate: the bar starts its own timer and the block moves along the
  // track without the event loop running.
  bar->set_orientation(Orientation::HORIZONTAL);
  frame->validate();
  drain();
  bar->set_indeterminate(true);
  CHECK(bar->is_indeterminate());
  bar->set_animation_interval(std::chrono::milliseconds(1));
  auto const animation_origin = bar->get_location_on_screen();
  auto const animation_width = bar->get_width();
  auto first_fill = [&](util::PaintSnapshot const &shot) {
    for (auto x = 0; x < animation_width; ++x) {
      if (shot.at(animation_origin.x + x, animation_origin.y).background == fill) {
        return x;
      }
    }
    return -1;
  };
  snapshot = util::PaintSnapshot::capture(screen.get_size());
  CHECK(first_fill(snapshot) == 0);
  for (auto i = 0; i < 10; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    screen.run_pending_timers();
  }
  snapshot = util::PaintSnapshot::capture(screen.get_size());
  CHECK(first_fill(snapshot) > 0);
  bar->set_indeterminate(false);
  CHECK(not bar->is_indeterminate());

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_ProgressBar: ok\n");
}
