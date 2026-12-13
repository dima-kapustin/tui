// Tests of StatusBar: the three slot positions, the transient message and its
// owned timeout, ellipsis truncation, the severity foregrounds and the empty
// bar. The emission is replayed on a small VT model that records each cell's
// glyph and foreground, so the painted colors are checked directly.

#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/StatusBar.h>
#include <tui++/TextMetrics.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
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

struct Cell {
  std::string glyph = " ";
  std::string foreground = "-";
  std::string background = "-";
};

struct VtModel {
  int rows;
  int cols;
  std::vector<Cell> cells;
  int cursor_row = 0;
  int cursor_col = 0;
  std::string foreground = "-";
  std::string background = "-";

  VtModel(int rows, int cols) :
      rows(rows), cols(cols), cells(std::size_t(rows * cols)) {
  }

  Cell& at(int row, int col) {
    return this->cells[std::size_t(row * this->cols + col)];
  }

  Cell const& at(int row, int col) const {
    return this->cells[std::size_t(row * this->cols + col)];
  }

  void blank(int row) {
    for (auto col = 0; col < this->cols; ++col) {
      this->at(row, col) = Cell { };
    }
  }

  void set_sgr(std::vector<int> const &params) {
    auto i = std::size_t { 0 };
    while (i < params.size()) {
      auto code = params[i];
      if (code == 0) {
        this->foreground = "-";
        this->background = "-";
      } else if (code == 39) {
        this->foreground = "-";
      } else if (code == 49) {
        this->background = "-";
      } else if ((code == 38 or code == 48) and i + 4 < params.size() and params[i + 1] == 2) {
        auto value = std::to_string(params[i + 2]) + "," + std::to_string(params[i + 3]) + "," + std::to_string(params[i + 4]);
        if (code == 38) {
          this->foreground = value;
        } else {
          this->background = value;
        }
        i += 5;
        continue;
      }
      ++i;
    }
  }

  void write(std::string_view glyph) {
    auto &cell = this->at(this->cursor_row, this->cursor_col);
    cell.glyph = std::string(glyph);
    cell.foreground = this->foreground;
    cell.background = this->background;
    if (++this->cursor_col >= this->cols) {
      this->cursor_col = this->cols - 1;
    }
  }

  void apply(std::string_view stream) {
    enum class State { TEXT, ESC, CSI };
    auto state = State::TEXT;
    auto params = std::vector<int> { };
    auto param = 0;
    auto have_param = false;
    auto i = std::size_t { 0 };
    while (i < stream.size()) {
      auto c = static_cast<unsigned char>(stream[i]);
      switch (state) {
      case State::TEXT:
        if (c == 0x1B) {
          state = State::ESC;
          ++i;
        } else if (c >= 0x20) {
          auto length = std::size_t { 1 };
          if (c >= 0xF0) {
            length = 4;
          } else if (c >= 0xE0) {
            length = 3;
          } else if (c >= 0xC0) {
            length = 2;
          }
          length = std::min(length, stream.size() - i);
          write(stream.substr(i, length));
          i += length;
        } else {
          ++i;
        }
        break;

      case State::ESC:
        state = c == '[' ? State::CSI : State::TEXT;
        params.clear();
        param = 0;
        have_param = false;
        ++i;
        break;

      case State::CSI:
        if (c >= '0' and c <= '9') {
          param = param * 10 + (c - '0');
          have_param = true;
        } else if (c == ';') {
          params.push_back(have_param ? param : 0);
          param = 0;
          have_param = false;
        } else {
          if (have_param) {
            params.push_back(param);
          }
          switch (c) {
          case 'm':
            set_sgr(params);
            break;
          case 'H':
          case 'f':
            this->cursor_row = std::clamp((params.size() > 0 ? params[0] : 1) - 1, 0, this->rows - 1);
            this->cursor_col = std::clamp((params.size() > 1 ? params[1] : 1) - 1, 0, this->cols - 1);
            break;
          case 'J':
            if (not params.empty() and params[0] == 2) {
              for (auto row = 0; row < this->rows; ++row) {
                blank(row);
              }
            }
            break;
          default:
            break;
          }
          state = State::TEXT;
        }
        ++i;
        break;
      }
    }
  }

  // The first row and column holding `text`; -1 when absent.
  int find_row(std::string_view text) const {
    for (auto row = 0; row < this->rows; ++row) {
      auto line = std::string { };
      for (auto col = 0; col < this->cols; ++col) {
        line += this->at(row, col).glyph;
      }
      if (line.find(text) != std::string::npos) {
        return row;
      }
    }
    return -1;
  }

  // The first column holding `text`; -1 when absent. The search is cell-based:
  // a border glyph is several UTF-8 bytes but one cell.
  int find_col(int row, std::string_view text) const {
    auto line = std::string { };
    auto offsets = std::vector<std::size_t> { };
    for (auto col = 0; col < this->cols; ++col) {
      offsets.push_back(line.size());
      line += this->at(row, col).glyph;
    }
    auto pos = line.find(text);
    if (pos == std::string::npos) {
      return -1;
    }
    for (auto col = 0; col < this->cols; ++col) {
      if (offsets[std::size_t(col)] == pos) {
        return col;
      }
    }
    return -1;
  }
};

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

void test_elide() {
  auto metrics = screen.get_text_metrics();
  CHECK(metrics->elide("abcdef", 6) == "abcdef");
  CHECK(metrics->elide("abcdef", 7) == "abcdef");
  CHECK(metrics->elide("abcdef", 0).empty());
  CHECK(metrics->elide("abcdef", 1) == "\xE2\x80\xA6");

  auto cut = metrics->elide("abcdef", 5);
  CHECK(metrics->get_width(cut) <= 5);
  CHECK(cut.size() > 3 and cut.compare(cut.size() - 3, 3, "\xE2\x80\xA6") == 0);

  // A wide glyph is never split: two two-cell glyphs plus the ellipsis fill
  // exactly five cells.
  auto wide = metrics->elide("汉字汉字", 5);
  CHECK(metrics->get_width(wide) <= 5);
  CHECK(wide == "汉字\xE2\x80\xA6");
}

void test_slots_and_message() {
  auto *text_screen = dynamic_cast<TextScreen*>(&screen);
  CHECK(text_screen);
  auto metrics = screen.get_text_metrics();

  auto look_and_feel = screen.get_look_and_feel();
  look_and_feel->load_theme_text(R"(
StatusBar {
    BackgroundColor: #101010
    ForegroundColor: #e0e0e0
    InfoForegroundColor: #00aa00
    WarnForegroundColor: #d0a000
    ErrorForegroundColor: #dd0000
}
)");

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 4 });
  auto bar = make_component<StatusBar>();
  frame->get_content_pane()->add(bar, BorderLayout::NORTH);
  frame->set_visible(true);
  drain_events();

  CHECK(bar->get_preferred_size().height == metrics->get_line_height());
  CHECK((bar->get_background_color() == Color { 0x10, 0x10, 0x10 }));
  CHECK((bar->get_foreground_color() == Color { 0xE0, 0xE0, 0xE0 }));

  bar->set_text(StatusBar::Slot::START, "left");
  bar->set_text(StatusBar::Slot::CENTER, "mid");
  bar->set_text(StatusBar::Slot::END, "right\r\nnext");
  CHECK(bar->get_text(StatusBar::Slot::END) == "right  next");

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto reemit = [&] {
    drain_events();
    text_screen->clear();
    screen.refresh();
    auto bytes = capture.str();
    capture.str({ });
    auto model = VtModel { 4, 40 };
    model.apply(bytes);
    return model;
  };

  auto model = reemit();
  auto row = model.find_row("left");
  CHECK(row >= 0);
  auto bar_at = bar->get_location_on_screen();
  auto bar_width = bar->get_width();
  auto start_width = metrics->get_width(bar->get_text(StatusBar::Slot::START));
  auto end_width = metrics->get_width(bar->get_text(StatusBar::Slot::END));
  auto center_width = metrics->get_width(bar->get_text(StatusBar::Slot::CENTER));
  CHECK(row == bar_at.y);
  CHECK(model.find_col(row, "left") == bar_at.x);
  CHECK(model.find_col(row, "right  next") == bar_at.x + bar_width - end_width);
  // The center sits in the gap between the slots, centered in what they leave.
  CHECK(model.find_col(row, "mid")
        == bar_at.x + start_width + (bar_width - start_width - end_width - center_width) / 2);
  for (auto col = bar_at.x; col < bar_at.x + bar_width; ++col) {
    CHECK(model.at(row, col).background == "16,16,16");
  }
  auto center_col = model.find_col(row, "mid");
  CHECK(model.at(row, center_col).foreground == "224,224,224");

  // A message replaces the center slot only; the persistent text stays set and
  // comes back when the message clears.
  bar->set_message("busy", StatusBar::Severity::ERROR, std::chrono::milliseconds { 5000 });
  CHECK(bar->has_message());
  CHECK(bar->get_text(StatusBar::Slot::CENTER) == "mid");
  model = reemit();
  row = model.find_row("busy");
  CHECK(row >= 0);
  center_col = model.find_col(row, "busy");
  CHECK(model.at(row, center_col).foreground == "221,0,0");
  CHECK(model.find_col(row, "mid") < 0);

  // The latest message replaces the previous one and changes the severity.
  bar->set_message("warn", StatusBar::Severity::WARN, std::chrono::milliseconds { 5000 });
  model = reemit();
  row = model.find_row("warn");
  CHECK(row >= 0);
  CHECK(model.at(row, model.find_col(row, "warn")).foreground == "208,160,0");
  CHECK(model.find_row("busy") < 0);

  // A non-positive timeout keeps the message; clear_message restores the
  // persistent center text and its ordinary foreground.
  bar->set_message("info", StatusBar::Severity::INFO, std::chrono::milliseconds::zero());
  std::this_thread::sleep_for(std::chrono::milliseconds { 20 });
  screen.run_pending_timers();
  CHECK(bar->has_message());
  bar->clear_message();
  CHECK(not bar->has_message());
  CHECK(bar->get_message().empty());
  model = reemit();
  row = model.find_row("mid");
  CHECK(row >= 0);
  CHECK(model.find_row("info") < 0);

  // The timeout clears the message by itself.
  bar->set_message("gone", StatusBar::Severity::ERROR, std::chrono::milliseconds { 10 });
  CHECK(bar->has_message());
  std::this_thread::sleep_for(std::chrono::milliseconds { 30 });
  screen.run_pending_timers();
  CHECK(not bar->has_message());

  // The end slot keeps the right edge; the center is elided into what is left
  // and never paints past the bar's width.
  bar->set_text(StatusBar::Slot::START, "0123456789");
  bar->set_text(StatusBar::Slot::END, "9876543210");
  bar->set_message("a very long message", StatusBar::Severity::INFO, std::chrono::milliseconds { 5000 });
  model = reemit();
  row = model.find_row("0123");
  CHECK(row >= 0);
  CHECK(model.find_col(row, "9876543210") >= 0);
  auto bar_text = std::string { };
  for (auto col = bar_at.x; col < bar_at.x + bar_width; ++col) {
    bar_text += model.at(row, col).glyph;
  }
  CHECK(bar_text.find("\xE2\x80\xA6") != std::string::npos);

  bar->clear_message();
  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain_events();
  look_and_feel->load_theme({});
}

void test_empty_bar() {
  auto look_and_feel = screen.get_look_and_feel();
  look_and_feel->load_theme({});

  auto frame = make_component<Frame>();
  frame->set_size({ 20, 4 });
  auto bar = make_component<StatusBar>();
  frame->get_content_pane()->add(bar, BorderLayout::NORTH);
  frame->set_visible(true);
  drain_events();

  CHECK(not bar->has_message());
  CHECK(bar->get_preferred_size().width == 0);
  CHECK(bar->get_text(StatusBar::Slot::START).empty());
  bar->clear_message();

  auto &text = dynamic_cast<TextScreen&>(screen);
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  text.clear();
  screen.refresh();
  auto bytes = capture.str();
  std::cout.rdbuf(old_cout);

  auto model = VtModel { 4, 20 };
  model.apply(bytes);
  auto bar_at = bar->get_location_on_screen();
  CHECK(bar_at.y >= 0 and bar_at.y < 4);
  for (auto col = bar_at.x; col < bar_at.x + bar->get_width(); ++col) {
    CHECK(model.at(bar_at.y, col).glyph == " ");
  }

  frame->set_visible(false);
  drain_events();
}

}

void test_StatusBar() {
  std::fprintf(stderr, "test_StatusBar: slots, message timeout, truncation and severity colors\n");
  test_elide();
  test_slots_and_message();
  test_empty_bar();
  std::fprintf(stderr, "test_StatusBar: ok\n");
}
