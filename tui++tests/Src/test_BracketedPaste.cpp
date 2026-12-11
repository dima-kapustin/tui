// Tests of bracketed paste: the payload state machine (ESC/[ data, CR folding,
// split markers, empty blocks and the overflow cap) and the text components'
// insertion through the paste event.

#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/TextArea.h>
#include <tui++/TextField.h>
#include <tui++/event/PasteEvent.h>
#include <tui++/terminal/BracketedPaste.h>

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

std::string decode(std::string_view bytes, std::size_t limit = BracketedPaste::DEFAULT_LIMIT) {
  auto paste = BracketedPaste { limit };
  for (auto c : bytes) {
    if (paste.feed(c)) {
      break;
    }
  }
  CHECK(paste.ended());
  return paste.take();
}

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

void test_payload() {
  CHECK(decode("hello\x1b[201~") == "hello");
  CHECK(decode("\x1b[201~").empty());

  // ESC and '[' are data unless the exact end marker completes. Content that
  // looks like another control sequence stays in the block.
  auto data = std::string { "x\x1b[1;31mred\x1b[0m [brackets] \x1b[20" };
  CHECK(decode(data + "\x1b[201~") == data);

  // CRLF and CR fold to one newline, not two.
  CHECK(decode("a\r\nb\rc\n\x1b[201~") == "a\nb\nc\n");

  // The end marker itself may be split anywhere across reads.
  auto split = BracketedPaste { };
  CHECK(not split.feed('\x1b'));
  CHECK(not split.feed('['));
  CHECK(not split.feed('2'));
  CHECK(not split.feed('0'));
  CHECK(not split.feed('1'));
  CHECK(split.feed('~'));
  CHECK(split.ended());
  CHECK(split.text().empty());

  // A mismatching marker prefix becomes data and the current byte is handled
  // normally.
  CHECK(decode("a\x1b[20xb\x1b[201~") == "a\x1b[20xb");

  // The buffer keeps what fits and discards the rest, still finding the end.
  CHECK(decode("abcdef\x1b[201~", 4) == "abcd");
}

void test_widget_insertion() {
  auto frame = make_component<Frame>();
  frame->set_size({ 40, 10 });

  auto field = make_component<TextField>();
  auto area = make_component<TextArea>();
  frame->get_content_pane()->add(field);
  frame->get_content_pane()->add(area);
  frame->set_visible(true);
  drain();

  auto field_paste = PasteEvent { field, "a\r\nb\tc" };
  field->dispatch_event(field_paste);
  CHECK(field->get_text() == "a b\tc");
  CHECK(field->get_caret_position() == field->get_text().size());
  CHECK(field_paste.consumed);

  auto area_paste = PasteEvent { area, "a\r\nb\tc" };
  area->dispatch_event(area_paste);
  CHECK(area->get_text() == "a\r\nb\tc");
  CHECK(area->get_caret() == area->get_text().size());
  CHECK(area_paste.consumed);

  // Read-only components ignore the block and leave their content alone.
  field->set_editable(false);
  auto field_readonly = PasteEvent { field, "ignored" };
  field->dispatch_event(field_readonly);
  CHECK(field->get_text() == "a b\tc");

  area->set_readonly(true);
  auto area_readonly = PasteEvent { area, "ignored" };
  area->dispatch_event(area_readonly);
  CHECK(area->get_text() == "a\r\nb\tc");

  frame->set_visible(false);
  drain();
}

}

void test_BracketedPaste() {
  std::fprintf(stderr, "test_BracketedPaste: payload decoding and text insertion\n");
  test_payload();
  test_widget_insertion();
  std::fprintf(stderr, "test_BracketedPaste: ok\n");
}
