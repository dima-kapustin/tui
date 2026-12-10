// Tests of the TextArea syntax highlight: the painted token colours, the
// per-line state cache surviving an edit, and turning the highlighter off.
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextArea.h>
#include <tui++/TextBuffer.h>
#include <tui++/Viewport.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/syntax/Syntax.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

using namespace tui;

namespace {

// The colour parameters, not a whole sequence: a token with a font style is
// emitted with the attributes in the same SGR.
std::string rgb(Color const &color) {
  return "38;2;" + std::to_string(color.red()) + ";" + std::to_string(color.green()) + ";" + std::to_string(color.blue());
}

}

void test_TextAreaSyntax() {
  std::fprintf(stderr, "test_TextAreaSyntax: painted tokens, edit invalidation\n");
  terminal.set_type("text");

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());

  auto buffer = TextBuffer::create_empty();
  buffer->replace(0, 0, "int value = 42; // note\nif (value) return;\nstd::string name;\nobject.method(1);\n");
  buffer->scan_to_end();

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto area = make_component<TextArea>();
  area->set_buffer(buffer);
  // A steady caret: the blink would repaint its cell on its own schedule.
  area->set_caret_blink_rate(std::chrono::milliseconds::zero());
  area->set_highlighter(syntax::find("cpp"));
  pane->set_viewport_view(area);
  frame->set_visible(true);

  auto drain = [] {
    while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    }
  };
  auto paint = [&] {
    drain();
    capture.str({ });
    dynamic_cast<TextScreen &>(screen).clear();
    screen.refresh();
    return capture.str();
  };

  auto theme = laf::LookAndFeel::get_current_theme();
  auto keyword = theme->get<Color>("TextArea.Syntax.Keyword.ForegroundColor", Color { 1, 2, 3 });
  auto type = theme->get<Color>("TextArea.Syntax.Type.ForegroundColor", Color { 4, 5, 6 });
  auto comment = theme->get<Color>("TextArea.Syntax.Comment.ForegroundColor", Color { 7, 8, 9 });
  assert((keyword != Color { 1, 2, 3 }));
  assert((type != Color { 4, 5, 6 }));
  assert((comment != Color { 7, 8, 9 }));

  // Every classified run reaches the terminal in its theme colour, and the
  // text itself is unchanged.
  auto stream = paint();
  assert(stream.find("value") != std::string::npos);
  assert(stream.find("method") != std::string::npos);
  assert(stream.find(rgb(keyword)) != std::string::npos);
  assert(stream.find(rgb(type)) != std::string::npos);
  assert(stream.find(rgb(comment)) != std::string::npos);

  // An edit through the buffer drops the cached states from its line; the
  // next paint lexes the edited line and the ones below it again.
  buffer->replace(0, 3, "char");
  auto edited = paint();
  assert(edited.find("char") != std::string::npos);
  assert(edited.find(rgb(type)) != std::string::npos);

  // With the highlighter cleared the rows paint in the area's own foreground.
  area->set_highlighter(nullptr);
  auto plain = paint();
  assert(plain.find("value") != std::string::npos);
  assert(plain.find(rgb(keyword)) == std::string::npos);
  assert(plain.find(rgb(type)) == std::string::npos);
  assert(plain.find(rgb(comment)) == std::string::npos);

  std::cout.rdbuf(old_cout);
}
