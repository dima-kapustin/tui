// Exercises Hyperlink and the text screen's OSC 8 emission: the URI
// sanitization, value equality, and the open/close sequences a linked cell
// costs before a plain cell closes the link.
#include <tui++/Color.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Hyperlink.h>
#include <tui++/Screen.h>

#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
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

// Paints one linked row and one plain row, so the screen must open the link
// for the first and close it before the second.
class LinkProbe: public Component {
  std::shared_ptr<Hyperlink const> link;

public:
  explicit LinkProbe(std::shared_ptr<Hyperlink const> link) :
      link(std::move(link)) {
  }

protected:
  void paint_component(Graphics &g) override {
    g.set_foreground_color(WHITE_COLOR);
    g.set_background_color(BLACK_COLOR);
    g.set_hyperlink(this->link);
    g.draw_string("linked", 0, 0);
    g.set_hyperlink({ });
    g.draw_string("plain", 0, 1);
  }
};

}

static_assert(is_fragment_uri("#anchor"));
static_assert(not is_fragment_uri(""));
static_assert(not is_fragment_uri("https://example.com/#anchor"));

void test_Hyperlink() {
  // Control bytes never reach the URI, and a sanitized URI compares as the
  // cleaned text.
  auto sanitized = Hyperlink { "https://example.com/\x1b" "bad\x01" "target" };
  CHECK(sanitized.get_uri() == "https://example.com/badtarget");
  CHECK(sanitized == Hyperlink { "https://example.com/badtarget" });
  CHECK(not (sanitized == Hyperlink { "https://example.com/other" }));

  auto empty = Hyperlink { "" };
  CHECK(empty.is_empty());
  CHECK(empty.get_uri().empty());
  CHECK(Hyperlink { "\x01\x1F\x7F" }.is_empty());

  // The text backend emits the OSC 8 open sequence before the linked cells
  // and the close sequence before the plain cells that follow them. The
  // capture follows test_TableUI: show a real frame, re-emit it, and inspect
  // the escape stream before the frame hides.
  terminal.set_type("text");

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());

  auto uri = std::string { "https://example.com/linked" };
  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  frame->add(make_component<LinkProbe>(std::make_shared<Hyperlink const>(uri)));

  frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();

  auto emitted = capture.str();
  frame->set_visible(false);
  std::cout.rdbuf(old_cout);

  auto open = "\x1b]8;;" + uri + "\x1b\\";
  auto close = std::string { "\x1b]8;;\x1b\\" };
  auto open_at = emitted.find(open);
  auto linked_at = emitted.find("linked");
  CHECK(open_at != std::string::npos);
  CHECK(linked_at != std::string::npos);
  CHECK(open_at < linked_at);

  // The linked cells end at the close, and the plain text follows it.
  auto close_at = emitted.find(close, linked_at);
  CHECK(close_at != std::string::npos);
  auto plain_at = emitted.find("plain", close_at);
  CHECK(plain_at != std::string::npos);
}
