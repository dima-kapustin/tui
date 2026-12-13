// Tests of the TextArea's whole-document and layout ergonomics: get/set/clear,
// the grow-rows preferred height, tab cell accounting and the placeholder.
//
// The placeholder test shows a real Frame on the text screen, captures the
// emitted escape stream and checks the hint appears or disappears with the
// buffer; the focused empty area still shows the hint after its first glyph,
// with the caret painted over it.

#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TextArea.h>
#include <tui++/TextMetrics.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>

using namespace tui;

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
  assert(not "event queue did not drain");
}

void test_round_trip() {
  auto area = make_component<TextArea>();
  area->set_text("one\ntwo");
  assert(area->get_text() == "one\ntwo");
  assert(area->get_caret() == 7);

  area->set_text("x");
  assert(area->get_text() == "x");
  assert(area->get_caret() == 1);

  area->clear_text();
  assert(area->get_text().empty());
  assert(area->get_caret() == 0);
}

void test_grow_rows() {
  auto area = make_component<TextArea>();
  auto line = screen.get_text_metrics()->get_line_height();

  auto width = area->get_preferred_size().width;
  area->set_grow_rows(1, 6);
  assert(area->get_preferred_size().width == width);
  assert(area->get_preferred_size().height == line); // 0 newlines

  area->set_text("a\n");
  assert(area->get_preferred_size().height == 2 * line); // 1 newline

  area->set_text("a\nb\nc\nd");
  assert(area->get_preferred_size().height == 4 * line); // 3 newlines

  auto eight = std::string { };
  for (auto i = 0; i < 8; ++i) {
    eight += "x\n";
  }
  area->set_text(eight);
  assert(area->get_preferred_size().height == 6 * line); // capped

  // Deleting a newline shrinks the area again.
  area->set_text("a\nb\nc\nd");
  area->set_caret(4); // before 'c', after the second newline
  area->delete_backward();
  assert(area->get_text() == "a\nbc\nd");
  assert(area->get_preferred_size().height == 3 * line);
}

void test_tab_cells() {
  auto area = make_component<TextArea>();
  auto cell = screen.get_text_metrics()->get_char_width('M');

  area->set_text("a\tb\n");
  // Three text cells plus the one-cell caret column at the line end.
  assert(area->get_preferred_size().width == 4 * cell);

  area->set_caret(2); // after 'a' and the tab
  assert(area->get_popup_menu_location().x == 2 * cell);
  area->set_caret(3); // after 'b'
  assert(area->get_popup_menu_location().x == 3 * cell);
}

void test_placeholder_paint() {
  auto laf = screen.get_look_and_feel();
  auto &text = dynamic_cast<TextScreen &>(screen);

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto content = frame->get_content_pane();
  auto area = make_component<TextArea>();
  area->set_placeholder("Type here");
  auto sink = make_component<Button>("Sink");
  content->add(area, BorderLayout::NORTH);
  content->add(sink, BorderLayout::SOUTH);
  frame->set_visible(true);
  drain_events();

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto paint = [&] {
    drain_events();
    text.clear();
    screen.refresh();
    auto bytes = capture.str();
    capture.str({ });
    return bytes;
  };

  // Unfocused and empty: the whole hint is visible.
  sink->request_focus(FocusEvent::Cause::ACTIVATION);
  assert(paint().find("Type here") != std::string::npos);

  // Focused and empty: the caret covers the hint's first glyph.
  area->request_input_focus();
  assert(area->is_focus_owner());
  assert(paint().find("ype here") != std::string::npos);

  // Content replaces the hint; clearing brings it back.
  area->set_text("x");
  assert(paint().find("Type here") == std::string::npos);
  area->clear_text();
  assert(paint().find("ype here") != std::string::npos);
  sink->request_focus(FocusEvent::Cause::ACTIVATION);
  assert(paint().find("Type here") != std::string::npos);

  // The hint uses the theme's placeholder color.
  laf->load_theme_text("TextArea {\n    PlaceholderForegroundColor: #123456\n}\n");
  text.set_color_depth(Terminal::ColorDepth::TRUECOLOR);
  auto colored = paint();
  assert(colored.find("\x1b[38;2;18;52;86m") != std::string::npos);
  assert(colored.find("Type here") != std::string::npos);

  laf->load_theme({ });
  text.set_color_depth(Terminal::ColorDepth::TRUECOLOR);
  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain_events();
}

}

void test_TextAreaErgonomics() {
  std::fprintf(stderr, "test_TextAreaErgonomics: whole-document access, grow rows, tabs and the placeholder\n");
  test_round_trip();
  test_grow_rows();
  test_tab_cells();
  test_placeholder_paint();
  std::fprintf(stderr, "test_TextAreaErgonomics: ok\n");
}
