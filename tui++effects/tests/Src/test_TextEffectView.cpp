// Exercises TextEffectView on the text screen: its preferred size follows the
// grid and the backend metrics, cells paint their glyph and color while empty
// cells leave the backdrop visible, and a wide glyph paints its continuation.
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/effects/TextEffectView.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/PaintSnapshot.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;
using namespace tui::effects;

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

}

void test_TextEffectView() {
  std::fprintf(stderr, "test_TextEffectView: preferred size, cells, backdrop and wide glyphs\n");
  terminal.set_type("text");

  auto const dim = screen.get_size();
  auto const red = Color { 255, 0, 0 };
  auto const blue = Color { 0, 0, 255 };
  auto const green = Color { 0, 200, 0 };

  auto frame = make_component<Frame>();
  frame->set_size(dim);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto host = make_component<Panel>();
  host->set_background_color(green);
  host->set_layout(std::make_shared<BorderLayout>());
  auto view = make_component<TextEffectView>();
  CellGrid grid { 6, 3 };
  grid.set_text(0, 0, "Hi", red);
  grid.at(0, 2).glyph = Char { '!' };
  grid.at(0, 2).foreground = blue;
  view->set_grid(grid);
  CHECK((view->get_preferred_size() == Dimension { 6, 3 }));
  host->add(view, BorderLayout::NORTH);
  content->add(host, BorderLayout::CENTER);
  frame->set_visible(true);
  drain_events();

  auto origin = view->get_location_on_screen();
  CHECK(origin.x >= 0 and origin.y >= 0);
  auto snapshot = util::PaintSnapshot::capture(dim);
  auto at = [&](int column, int row) -> util::PaintSnapshot::Cell const& {
    return snapshot.at(origin.x + column, origin.y + row);
  };

  CHECK(at(0, 0).glyph == "H");
  CHECK((at(0, 0).foreground == red));
  CHECK((at(0, 0).background == green));
  CHECK(at(1, 0).glyph == "i");
  CHECK((at(1, 0).foreground == red));

  // Empty cells and empty rows paint nothing, leaving the host's face.
  CHECK(at(2, 0).glyph == " ");
  CHECK((at(2, 0).background == green));
  CHECK(at(0, 1).glyph == " ");
  CHECK((at(0, 1).background == green));
  CHECK(at(0, 2).glyph == "!");
  CHECK((at(0, 2).foreground == blue));
  CHECK((at(0, 2).background == green));

  // A wide glyph keeps the cell after it as its continuation.
  CellGrid wide { 4, 1 };
  wide.set_text(0, 0, "A\xE6\xB1\x89" "B", red);
  CHECK((view->get_preferred_size() == Dimension { 6, 3 }));
  view->set_grid(wide);
  CHECK((view->get_preferred_size() == Dimension { 4, 1 }));
  drain_events();
  origin = view->get_location_on_screen();
  snapshot = util::PaintSnapshot::capture(dim);
  CHECK(at(0, 0).glyph == "A");
  CHECK(at(1, 0).glyph == "\xE6\xB1\x89");
  CHECK(at(2, 0).continuation);
  CHECK((at(2, 0).background == green));
  CHECK(at(3, 0).glyph == "B");

  frame->set_visible(false);
  drain_events();
}
