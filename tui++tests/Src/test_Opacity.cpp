// Exercises subtree opacity: a component rendered through the text screen
// blends same-content colors and fades differing content through the live
// background, an opacity of 0 leaves the backdrop, a translucent sibling
// keeps the opaque sibling beneath it painted, and the sixel screen mixes the
// group's pixels with the framebuffer.
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/OverlayLayout.h>
#include <tui++/Screen.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/sixel/SixelGraphics.h>
#include <tui++/terminal/sixel/SixelScreen.h>
#include <tui++/util/PaintSnapshot.h>

#include <tui++/event/InvocationEvent.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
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

void drain_events() {
  auto &queue = screen.get_event_queue();
  for (auto i = 0; i < 2000; ++i) {
    auto event = queue.pop(std::chrono::milliseconds(2));
    if (not event) {
      return;
    }
    if (event->id == InvocationEvent::INVOCATION) {
      static_cast<InvocationEvent&>(*event).dispatch();
    }
  }
  std::abort();
}

Color mix(Color const &from, Color const &to, double amount) {
  auto channel = [amount](uint8_t a, uint8_t b) {
    return uint8_t(std::lround(a * (1 - amount) + b * amount));
  };
  return Color { channel(from.red(), to.red()), channel(from.green(), to.green()), channel(from.blue(), to.blue()) };
}

// A component with a flat face and one row of text, painted directly so the
// opacity path does not depend on a look-and-feel.
class Block: public Component {
public:
  Block(Color fill, std::string text, Color text_color) :
      fill(fill), text(std::move(text)), text_color(text_color) {
    set_opaque(true);
  }

  void paint(Graphics &g) override {
    g.set_background_color(this->fill);
    g.set_foreground_color(this->text_color);
    g.fill_rect(0, 0, get_width(), get_height());
    g.draw_string(this->text, 0, 0);
  }

private:
  Color fill;
  std::string text;
  Color text_color;
};

Color pixel_at(SixelScreen const &sixel, int x, int y) {
  auto const *pixels = sixel.debug_pixels();
  auto const index = (std::size_t(y) * std::size_t(sixel.get_pixel_width()) + std::size_t(x)) * 3;
  return Color { pixels[index], pixels[index + 1], pixels[index + 2] };
}

void check_sixel_opacity() {
  auto sixel = SixelScreen { { 8, 8 }, { 16, 16 } };
  auto g = SixelGraphics { sixel };

  auto const blue = Color { 0, 0, 200 };
  auto const red = Color { 200, 0, 0 };
  auto const green = Color { 0, 200, 0 };

  // Fill the backdrop, start a group over the whole screen, paint the layer
  // and end the group: the framebuffer ends up holding the mix.
  g.set_background_color(blue);
  g.fill_rect(0, 0, 16, 16);
  g.push_opacity(0, 0, 16, 16, 0.5);
  g.set_background_color(red);
  g.fill_rect(0, 0, 16, 16);
  g.pop_opacity();
  CHECK((pixel_at(sixel, 8, 8) == mix(blue, red, 0.5)));

  // Opacity 0 restores the saved pixels; opacity 1 keeps the layer.
  g.push_opacity(0, 0, 16, 16, 0.0);
  g.set_background_color(red);
  g.fill_rect(0, 0, 16, 16);
  g.pop_opacity();
  CHECK((pixel_at(sixel, 8, 8) == mix(blue, red, 0.5)));
  g.push_opacity(0, 0, 16, 16, 1.0);
  g.set_background_color(red);
  g.fill_rect(0, 0, 16, 16);
  g.pop_opacity();
  CHECK((pixel_at(sixel, 8, 8) == red));

  // Only the group's rectangle is composited: the pixels outside it keep
  // what they held.
  g.set_background_color(blue);
  g.fill_rect(0, 0, 16, 16);
  g.push_opacity(2, 2, 4, 4, 0.5);
  g.set_background_color(red);
  g.fill_rect(2, 2, 4, 4);
  g.pop_opacity();
  CHECK((pixel_at(sixel, 3, 3) == mix(blue, red, 0.5)));
  CHECK((pixel_at(sixel, 1, 1) == blue));
  CHECK((pixel_at(sixel, 6, 6) == blue));

  // Nested groups composite in order: the inner mix becomes the outer
  // group's layer.
  g.set_background_color(Color { 0, 0, 0 });
  g.fill_rect(0, 0, 16, 16);
  g.push_opacity(0, 0, 16, 16, 0.5);
  g.set_background_color(red);
  g.fill_rect(0, 0, 16, 16);
  g.push_opacity(0, 0, 16, 16, 0.5);
  g.set_background_color(green);
  g.fill_rect(0, 0, 16, 16);
  g.pop_opacity();
  g.pop_opacity();
  auto const inner = mix(red, green, 0.5);
  CHECK((pixel_at(sixel, 8, 8) == mix(Color { 0, 0, 0 }, inner, 0.5)));
}

}

void test_Opacity() {
  std::fprintf(stderr, "test_Opacity: text and sixel subtree compositing\n");
  terminal.set_type("text");

  check_sixel_opacity();

  auto const dim = screen.get_size();
  CHECK(dim.width > 12 and dim.height > 6);

  auto const blue = Color { 0, 0, 200 };
  auto const red = Color { 200, 0, 0 };
  auto const white = Color { 255, 255, 255 };
  auto const yellow = Color { 255, 255, 0 };

  auto frame = make_component<Frame>();
  frame->set_size(dim);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<OverlayLayout>(content.get()));
  // The overlay paints the last child first: base goes last so front paints
  // over it.
  auto front = make_component<Block>(red, "WXYZ", yellow);
  front->set_preferred_size(Dimension { 6, 2 });
  auto base = make_component<Block>(blue, "BCDE", white);
  base->set_preferred_size(Dimension { 6, 2 });
  content->add(front);
  content->add(base);
  frame->set_visible(true);
  drain_events();

  auto origin = front->get_location_on_screen();
  CHECK(origin.x >= 0 and origin.y >= 0);
  CHECK(front->get_width() >= 6 and front->get_height() >= 2);

  auto capture = [&] {
    return util::PaintSnapshot::capture(dim);
  };
  auto at = [&](util::PaintSnapshot const &snapshot, int column, int row) -> util::PaintSnapshot::Cell const& {
    return snapshot.at(origin.x + column, origin.y + row);
  };

  // Fully opaque: the front block covers the base and paints its own face.
  auto opaque = capture();
  CHECK(at(opaque, 0, 0).glyph == "W");
  CHECK((at(opaque, 0, 0).foreground == yellow));
  CHECK((at(opaque, 0, 0).background == red));

  // At half opacity the layer shows over the painted base: the glyph is the
  // layer's, the background is the blend of both faces, and the foreground
  // has faded into that background (the crossing point).
  front->set_opacity(0.5);
  auto half = capture();
  auto const half_bg = mix(blue, red, 0.5);
  CHECK(at(half, 0, 0).glyph == "W");
  CHECK((at(half, 0, 0).background == half_bg));
  CHECK((at(half, 0, 0).foreground == half_bg));

  // Same glyph on both sides (the blank fill row): both colors blend.
  CHECK(at(half, 0, 1).glyph == " ");
  CHECK((at(half, 0, 1).background == half_bg));
  CHECK((at(half, 0, 1).foreground == mix(white, yellow, 0.5)));

  // Below the midpoint the backdrop's glyph is the one visible, fading out
  // towards the blended background.
  front->set_opacity(0.25);
  auto quarter = capture();
  auto const quarter_bg = mix(blue, red, 0.25);
  CHECK(at(quarter, 0, 0).glyph == "B");
  CHECK((at(quarter, 0, 0).background == quarter_bg));
  CHECK((at(quarter, 0, 0).foreground == mix(white, quarter_bg, 0.5)));

  // Opacity 0 skips the front entirely: the base is exactly as painted.
  front->set_opacity(0.0);
  auto hidden = capture();
  CHECK(at(hidden, 0, 0).glyph == "B");
  CHECK((at(hidden, 0, 0).foreground == white));
  CHECK((at(hidden, 0, 0).background == blue));

  // Back to opaque, then hide the whole window through its opacity.
  front->set_opacity(1.0);
  auto restored = capture();
  CHECK(at(restored, 0, 0).glyph == "W");
  frame->set_opacity(0.0);
  auto invisible = capture();
  CHECK(invisible.to_text().find('W') == std::string::npos);
  CHECK(invisible.to_text().find('B') == std::string::npos);

  frame->set_opacity(1.0);
  frame->set_visible(false);
  drain_events();
}
