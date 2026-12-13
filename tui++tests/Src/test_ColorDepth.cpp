// Exercises the text screen's color depth: a painted color is emitted as
// 24-bit SGR, as the xterm 256 palette, or as one of the 16 ANSI colors,
// depending on the depth, and switching the depth repaints the screen.
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

void test_ColorDepth() {
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size({ 20, 6 });
  auto panel = make_component<Panel>();
  panel->set_opaque(true);
  frame->add(panel);
  frame->set_visible(true);

  auto &text = dynamic_cast<TextScreen &>(screen);

  // Paints the panel's background in `depth` and returns the SGR bytes of
  // the repaint. The color is set first: changing the depth repaints the
  // screen itself, and its bytes belong to this capture.
  auto paint = [&](Terminal::ColorDepth depth, Color const &color) {
    panel->set_background_color(color);
    auto capture = std::ostringstream { };
    auto *old_cout = std::cout.rdbuf(capture.rdbuf());
    text.set_color_depth(depth);
    screen.refresh();
    std::cout.rdbuf(old_cout);
    return capture.str();
  };

  // Truecolor: the program's RGB reaches the terminal unchanged.
  auto truecolor = paint(Terminal::ColorDepth::TRUECOLOR, Color { 12, 34, 56 });
  CHECK(truecolor.find("\x1b[48;2;12;34;56m") != std::string::npos);

  // 256 colors: (0, 0, 95) is xterm cube entry 17.
  auto xterm = paint(Terminal::ColorDepth::XTERM256, Color { 0, 0, 95 });
  CHECK(xterm.find("\x1b[48;5;17m") != std::string::npos);
  CHECK(xterm.find("\x1b[48;2;") == std::string::npos);

  // 88 colors: (0, 139, 205) is cube entry 22 (16 + 1*4 + 2), emitted with
  // the same SGR form as the 256-color palette but decoded by the 88 table.
  auto xterm88 = paint(Terminal::ColorDepth::XTERM88, Color { 0, 139, 205 });
  CHECK(xterm88.find("\x1b[48;5;22m") != std::string::npos);
  CHECK(xterm88.find("\x1b[48;2;") == std::string::npos);

  // 16 colors: (0, 0, 128) is ANSI blue, background SGR 44.
  auto ansi = paint(Terminal::ColorDepth::ANSI16, Color { 0, 0, 128 });
  CHECK(ansi.find("\x1b[44m") != std::string::npos);
  CHECK(ansi.find("\x1b[48;5;") == std::string::npos);

  text.set_color_depth(Terminal::ColorDepth::TRUECOLOR);
  frame->set_visible(false);
  screen.refresh();
}
