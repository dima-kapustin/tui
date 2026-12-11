// Tests of PaintSnapshot: the escape-stream decoder (SGR colors and
// attributes, wide-glyph continuations), and the three pinned paints -- the
// TextArea placeholder with its caret, the focused IconButton's face-only
// inversion, and the StatusBar's slots and severity color.

#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/IconButton.h>
#include <tui++/Screen.h>
#include <tui++/StatusBar.h>
#include <tui++/TextArea.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/PaintSnapshot.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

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

// The first cell of `text` in the snapshot, found on the glyph grid (a row
// holds multi-byte border glyphs, so a byte search would report the wrong
// column).
std::pair<int, int> find(util::PaintSnapshot const &snapshot, std::string_view text) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x + int(text.size()) <= size.width; ++x) {
      auto match = true;
      for (auto k = std::size_t { 0 }; k < text.size(); ++k) {
        if (snapshot.at(x + int(k), y).glyph != std::string(1, text[k])) {
          match = false;
          break;
        }
      }
      if (match) {
        return { x, y };
      }
    }
  }
  return { -1, -1 };
}

}

void test_PaintSnapshot() {
  std::fprintf(stderr, "test_PaintSnapshot: decode, placeholder/caret, icon face and status bar\n");
  auto laf = screen.get_look_and_feel();
  laf->load_theme({});

  // The pure decoder: a wide glyph leaves a continuation cell, and the styles
  // decode into the cell.
  auto decoded = util::PaintSnapshot::decode("a\xE6\xB1\x89" "b", { 4, 1 });
  CHECK(decoded.to_text() == "a\xE6\xB1\x89" " b");
  CHECK(decoded.at(1, 0).glyph == "\xE6\xB1\x89");
  CHECK(decoded.at(2, 0).continuation);
  CHECK(decoded.at(3, 0).glyph == "b");
  auto styled = util::PaintSnapshot::decode("\x1b[38;2;1;2;3m\x1b[48;2;4;5;6m\x1b[7mX", { 1, 1 });
  CHECK((styled.at(0, 0).foreground == Color { 1, 2, 3 }));
  CHECK((styled.at(0, 0).background == Color { 4, 5, 6 }));
  CHECK(styled.at(0, 0).attributes & Attribute::INVERSE);

  auto dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dimension);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto area = make_component<TextArea>();
  area->set_placeholder("hint");
  content->add(area, BorderLayout::NORTH);

  auto icon = make_component<IconButton>("+", 1, 1);
  content->add(icon, BorderLayout::CENTER);

  auto bar = make_component<StatusBar>();
  bar->set_text(StatusBar::Slot::START, "left");
  bar->set_text(StatusBar::Slot::END, "right");
  content->add(bar, BorderLayout::SOUTH);
  frame->set_visible(true);
  drain();

  area->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();

  auto snapshot = util::PaintSnapshot::capture(dimension);
  auto [hint_x, hint_y] = find(snapshot, "hint");
  CHECK(hint_x >= 0);
  // The hint's first glyph carries the caret (inverse); the rest is the
  // placeholder color, and the caret stays at offset 0.
  CHECK(snapshot.at(hint_x, hint_y).attributes & Attribute::INVERSE);
  auto placeholder_color = laf::LookAndFeel::get<std::optional<Color>>("TextArea.PlaceholderForegroundColor");
  CHECK(placeholder_color.has_value());
  CHECK(snapshot.at(hint_x + 1, hint_y).foreground == placeholder_color);

  area->set_text("x");
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK(snapshot.to_text().find("hint") == std::string::npos);
  CHECK(snapshot.to_text().find("x") != std::string::npos);

  // The focused icon inverts its face cell only; the trailing gap keeps the
  // frame's background, and the parent background is the frame's face.
  icon->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  auto [icon_x, icon_y] = find(snapshot, "+");
  CHECK(icon_x >= 0);
  auto frame_background = laf::LookAndFeel::get<std::optional<Color>>("Frame.BackgroundColor");
  CHECK(frame_background.has_value());
  CHECK((snapshot.at(icon_x, icon_y).background == icon->get_foreground_color()));
  CHECK(snapshot.at(icon_x + 1, icon_y).background == frame_background);
  CHECK(snapshot.at(icon_x + 1, icon_y).glyph == " ");

  // The status bar shows its slots and paints the error message in the
  // severity color.
  bar->set_message("bad", StatusBar::Severity::ERROR, std::chrono::milliseconds::zero());
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  auto [left_x, left_y] = find(snapshot, "left");
  CHECK(left_x >= 0);
  auto [bad_x, bad_y] = find(snapshot, "bad");
  CHECK(bad_x >= 0);
  CHECK(bad_y == left_y);
  CHECK((snapshot.at(bad_x, bad_y).foreground == RED_COLOR));
  auto error_color = laf::LookAndFeel::get<std::optional<Color>>("StatusBar.ErrorForegroundColor");
  CHECK(error_color == RED_COLOR);

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_PaintSnapshot: ok\n");
}
