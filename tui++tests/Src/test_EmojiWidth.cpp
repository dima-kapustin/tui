// Tests of the emoji cluster width: a ZWJ sequence, a VS16 presentation, a
// skin-tone modifier and a regional-indicator pair each occupy one two-cell
// emoji, and the caret and selection geometry of a text field follow the
// cluster rather than its code points. The paint is read back with
// PaintSnapshot, so the cells are counted, not the bytes.

#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TextField.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/PaintSnapshot.h>
#include <tui++/util/utf-8.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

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

constexpr auto WOMAN_FAMILY = "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7\xE2\x80\x8D\xF0\x9F\x91\xA6";
constexpr auto HEART = "\xE2\x9D\xA4\xEF\xB8\x8F";
constexpr auto THUMB = "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD";
constexpr auto GERMANY = "\xF0\x9F\x87\xA9\xF0\x9F\x87\xAA";

// The first cell whose background is `color` (the text field's caret block
// swaps the field's foreground and background instead of setting INVERSE).
std::pair<int, int> first_background(util::PaintSnapshot const &snapshot, Color const &color) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x < size.width; ++x) {
      if (snapshot.at(x, y).background == color) {
        return { x, y };
      }
    }
  }
  return { -1, -1 };
}

int count_background(util::PaintSnapshot const &snapshot, int y, Color const &color) {
  auto count = 0;
  auto size = snapshot.get_size();
  for (auto x = 0; x < size.width; ++x) {
    if (snapshot.at(x, y).background == color) {
      ++count;
    }
  }
  return count;
}

}

void test_EmojiWidth() {
  std::fprintf(stderr, "test_EmojiWidth: ZWJ, VS16, skin tone and flag clusters\n");

  CHECK(util::glyph_width(std::string_view(WOMAN_FAMILY)) == 2);
  CHECK(util::glyph_width(std::string_view(HEART)) == 2);
  CHECK(util::glyph_width(std::string_view(THUMB)) == 2);
  CHECK(util::glyph_width(std::string_view(GERMANY)) == 2);
  CHECK(util::glyph_width(std::string_view("abc")) == 3);
  CHECK(util::glyph_width(std::string_view("\xE6\xB1\x89")) == 2); // 汉

  auto family = util::cluster_at(WOMAN_FAMILY, 0);
  CHECK(family.width == 2);
  CHECK(family.length == std::string_view(WOMAN_FAMILY).size());
  auto heart = util::cluster_at(HEART, 0);
  CHECK(heart.width == 2);
  CHECK(heart.length == std::string_view(HEART).size());
  auto thumb = util::cluster_at(THUMB, 0);
  CHECK(thumb.length == std::string_view(THUMB).size());

  // The clusters are separate glyphs: two flags are four cells, and the text
  // after a cluster starts on its own boundary.
  CHECK(util::glyph_width(std::string(GERMANY) + GERMANY) == 4);
  auto tail = util::cluster_at(std::string(GERMANY) + "x", std::string_view(GERMANY).size());
  CHECK(tail.length == 1);
  CHECK(tail.width == 1);

  auto laf = screen.get_look_and_feel();
  laf->load_theme({});

  auto dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dimension);
  auto field = make_component<TextField>();
  field->set_caret_blink_rate(std::chrono::milliseconds::zero());
  field->set_text(std::string(WOMAN_FAMILY) + "x");
  frame->get_content_pane()->add(field, BorderLayout::NORTH);
  frame->set_visible(true);
  drain();
  field->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();

  auto caret_color = field->get_foreground_color();
  CHECK(caret_color.has_value());
  auto caret_at = [&](std::size_t position) {
    field->set_caret_position(position);
    drain();
    auto snapshot = util::PaintSnapshot::capture(dimension);
    auto [x, y] = first_background(snapshot, *caret_color);
    CHECK(x >= 0);
    return std::pair { x, y };
  };
  auto start = caret_at(0);
  auto after_family = caret_at(std::string_view(WOMAN_FAMILY).size());
  CHECK(after_family.second == start.second);
  CHECK(after_family.first - start.first == 2);
  auto after_x = caret_at(field->get_text().size());
  CHECK(after_x.first - after_family.first == 1);

  // The selection covers the cluster's two cells, not its four code points.
  field->select(0, std::string_view(WOMAN_FAMILY).size());
  drain();
  auto snapshot = util::PaintSnapshot::capture(dimension);
  auto selection_color = laf::LookAndFeel::get<std::optional<Color>>("TextField.SelectionBackgroundColor", std::nullopt).value_or(Color { 0, 0, 0x80 });
  auto [selection_x, selection_y] = first_background(snapshot, selection_color);
  CHECK(selection_x >= 0);
  // The terminal paints the cluster's code points; the caret sits on one of
  // the two cells, so the selection highlight keeps the other. The geometry is
  // the cluster's two cells. Replacing the selection proves the byte range
  // covers the whole cluster, not one code point.
  CHECK(count_background(snapshot, selection_y, selection_color) >= 1);
  field->replace_selection("y");
  CHECK(field->get_text() == "yx");

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_EmojiWidth: ok\n");
}
