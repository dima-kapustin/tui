// Markdown demo for tui++.
//
// A standalone executable that exercises the MarkdownView component -- the
// block layout, the inline styles, link hit rectangles and OSC 8 painting, the
// GFM table child, the image pipeline and the Scrollable contract that lets a
// ScrollPane scroll it -- with either rendering backend:
//
//     MarkdownDemo                    built-in sample, text screen
//     MarkdownDemo text               same as the default
//     MarkdownDemo sixel              pixel-based sixel screen
//     MarkdownDemo --log-events       ... with the event/resize/graphics log on
//     MarkdownDemo --log-file F       ... with the log written to F
//     MarkdownDemo --record F         ... with the terminal bytes recorded to F
//     MarkdownDemo [text|sixel] [--log-events] [file]
//     MarkdownDemo [text|sixel] --stream [--rate N] [--chunk N] file
//
// The window is a Frame with a File/View menu bar and a one-line status panel
// under a ScrollPane whose view is the MarkdownView. The built-in sample covers
// H1/H2/H3 headings, bold/italic/strike/inline code/link spans, bullet and task
// lists, a nested quote, a fenced code block, a thematic break, a GFM table
// wide enough to wrap in an 80-100 column window, basic HTML (h2/b/a) and a
// local BMP image (`example.bmp`, resolved against the demo's assets directory
// or, for a file argument, the file's directory). An activated link hands its
// target to the status line. File > Exit or Ctrl+C quits; View > Look and Feel
// switches the backend live without restarting the program.
//
// --stream reads the file on a worker thread and feeds it to the view in
// chunks, throttled to --rate bytes per second (default 128 KiB/s, chunk size
// 4 KiB). The view paints every complete line as it arrives and follows the
// end, so the document grows and the scroll bar extends while the file is still
// being read; the status line reports the byte count. Scrolling with the bar
// or the wheel stops the follow (the content stays where the user scrolls it);
// scrolling back to the end resumes it. This is the slow-media/large-file use
// case: only the visible band is measured, and appended lines are rendered
// without re-parsing the document.
//
// Keys: arrows, Page Up/Down, Home and End scroll the document; the mouse wheel
// does too. A press on a link activates it and focuses the view; hovering it
// paints the link inverted and changes the terminal pointer to the hand where
// the terminal supports OSC 22.

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/MarkdownView.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/Timer.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

using namespace tui;

namespace {

constexpr auto SAMPLE_MARKDOWN = std::string_view { R"markdown(# tui++ MarkdownView

A paragraph with **bold**, *italic*, ~~struck~~ and `inline code` text plus a
[demo link](https://example.com) that the status line reports when clicked.

## Inline styles

Strong **weights**, slanted *shapes* and ~~retired~~ words mix with
`set_markdown()` and [a second link](https://example.com/docs) in one paragraph
that is long enough to wrap at a narrow viewport width.

### Lists

- First bullet with **bold** text
- Second bullet with a [link](https://example.com/list)
- Third bullet with `code`

- [x] Renders a checked task
- [ ] Renders an open task
- [x] Wraps a long task item at the viewport width

### Quotes

> The outer quote runs to the viewport width and shows the gutter bar.
>
> > The nested quote sits inside it with its own bar.
>
> Back at the outer level with **bold** text.

### Code

```cpp
auto view = make_component<MarkdownView>();
view->set_base_path("assets");
view->set_markdown(source);
```

---

### Tables

| Component | Purpose | Notes | Status | Owner |
| --- | --- | --- | --- | --- |
| MarkdownView | Lays out headings, paragraphs, lists, quotes and code | Wraps paragraphs and list items to the viewport width | Ready | UI team |
| ScrollPane | Provides the vertical scroll bar and the viewport | The markdown view tracks the viewport width, so the pane only adds the bars | Ready | UI team |
| Table | Paints a GFM table as a real Table child | Header cells and body cells wrap inside their columns at any width | Ready | UI team |
| Image | Draws a local BMP through the sixel screen | The image resolves against the base path and scales to the viewport | Ready | Graphics team |

## Basic HTML

<h2>An HTML heading</h2>

An HTML paragraph with <b>bold text</b> and
<a href="https://html.example/page">an HTML link</a>.

## Image

![sixel image](example.bmp)
)markdown" };

// The status panel under the pane. The text is recomputed after a link
// activation; the panel repaints only when the string actually changed.
class StatusLine: public Panel {
public:
  std::function<std::string()> text;

  void refresh() {
    auto current = this->text ? this->text() : std::string { };
    if (current != this->last) {
      this->last = std::move(current);
      repaint();
    }
  }

protected:
  void paint(Graphics &g) override {
    Panel::paint(g);
    auto foreground = get_foreground_color();
    if (foreground) {
      g.set_foreground_color(foreground);
    }
    // The status is one cell tall: cut it at the line's last whole column
    // (columns on the text screen, pixels divided by the glyph width on the
    // sixel screen).
    auto metrics = screen.get_text_metrics();
    auto columns = get_width() / std::max(1, metrics->get_char_width('M'));
    auto text = this->last;
    if (int(text.size()) > columns) {
      text.resize(std::size_t(std::max(0, columns)));
    }
    g.draw_string(text, 0, 0);
  }

private:
  std::string last;
};

// A simulated slow source: a worker thread reads the file in fixed-size
// chunks, throttles them to `rate` bytes per second, and queues them for the
// event-dispatch thread. The view is fed only from the timer, never from this
// thread.
class StreamReader {
public:
  StreamReader(std::filesystem::path path, std::size_t chunk, std::size_t rate) :
      path(std::move(path)), chunk_size(std::max<std::size_t>(1, chunk)), rate(std::max<std::size_t>(1, rate)),
      worker([this] { read(); }) {
  }

  ~StreamReader() {
    stop();
  }

  StreamReader(StreamReader const &) = delete;
  StreamReader &operator=(StreamReader const &) = delete;

  bool pop(std::string &chunk) {
    auto lock = std::lock_guard<std::mutex> { this->mutex };
    if (this->queue.empty()) {
      return false;
    }
    chunk = std::move(this->queue.front());
    this->queue.pop_front();
    return true;
  }

  bool is_done() {
    auto lock = std::lock_guard<std::mutex> { this->mutex };
    return this->done and this->queue.empty();
  }

  void stop() {
    {
      auto lock = std::lock_guard<std::mutex> { this->mutex };
      this->stopped = true;
    }
    this->wake.notify_all();
    if (this->worker.joinable()) {
      this->worker.join();
    }
  }

private:
  void read() {
    auto file = std::ifstream { this->path, std::ios::binary };
    auto next = std::chrono::steady_clock::now();
    while (file) {
      {
        auto lock = std::lock_guard<std::mutex> { this->mutex };
        if (this->stopped) {
          return;
        }
      }
      auto buffer = std::string(this->chunk_size, '\0');
      file.read(buffer.data(), std::streamsize(buffer.size()));
      auto const count = std::size_t(file.gcount());
      if (count == 0) {
        break;
      }
      buffer.resize(count);
      {
        auto lock = std::lock_guard<std::mutex> { this->mutex };
        if (this->stopped) {
          return;
        }
        this->queue.push_back(std::move(buffer));
      }
      auto const now = std::chrono::steady_clock::now();
      next += std::chrono::microseconds((std::int64_t(count) * 1'000'000) / std::int64_t(this->rate));
      if (next > now) {
        auto lock = std::unique_lock<std::mutex> { this->mutex };
        this->wake.wait_until(lock, next, [this] { return this->stopped; });
      } else {
        next = now;
      }
    }
    auto lock = std::lock_guard<std::mutex> { this->mutex };
    this->done = true;
  }

  std::filesystem::path path;
  std::size_t chunk_size;
  std::size_t rate;
  std::thread worker;
  std::mutex mutex;
  std::condition_variable wake;
  std::deque<std::string> queue;
  bool done = false;
  bool stopped = false;
};

struct DemoState {
  std::shared_ptr<Frame> frame;
  std::shared_ptr<MarkdownView> view;
  std::shared_ptr<StatusLine> status;
  // The Look and Feel menu's radio models outlive the menu, so the group is
  // owned by the state.
  std::shared_ptr<ButtonGroup> laf_group;
  std::string backend;
  std::string link;
  std::string note;
  // The slow-source reader and the dispatch-thread pump that feeds the view.
  std::unique_ptr<StreamReader> reader;
  std::unique_ptr<Timer> stream_timer;
  std::size_t streamed_bytes = 0;
  bool streaming = false;
};

// Drains a bounded byte budget from the reader each timer tick. The view is
// touched on the dispatch thread only; the reader thread just queues chunks.
void pump_stream(DemoState &state) {
  auto chunk = std::string { };
  auto budget = std::size_t { 64 * 1024 };
  auto appended = std::size_t { 0 };
  while (budget > 0 and state.reader and state.reader->pop(chunk)) {
    budget = chunk.size() >= budget ? 0 : budget - chunk.size();
    state.streamed_bytes += chunk.size();
    appended += chunk.size();
    state.view->append_markdown(chunk);
  }
  if (appended > 0) {
    // The trace log is read beside the paint and scroll lines, so each append
    // marks the stream position that produced them.
    log_event_ln("[stream] appended " << appended << " bytes, total " << state.streamed_bytes);
  }
  if (state.reader and state.reader->is_done()) {
    state.view->finish_markdown();
    state.reader.reset();
    state.streaming = false;
    if (state.stream_timer) {
      state.stream_timer->stop();
    }
    log_event_ln("[stream] complete at " << state.streamed_bytes << " bytes");
  }
  state.status->refresh();
}

struct MarkdownDemo {
  std::shared_ptr<Frame> frame;
  std::shared_ptr<DemoState> state;
};

// The status line shows the last activated link target, the startup note (a
// file that could not be read) or a short hint.
std::string status_text(DemoState const &state) {
  if (not state.link.empty()) {
    return "link: " + state.link;
  }
  if (state.streaming) {
    return "streaming " + std::to_string(state.streamed_bytes) + " bytes...";
  }
  if (state.stream_timer and not state.reader) {
    return "stream complete (" + std::to_string(state.streamed_bytes) + " bytes)";
  }
  if (not state.note.empty()) {
    return state.note;
  }
  return "click a link to show its target here; arrows, Page keys and the wheel scroll";
}

// The status line is one cell high. Only the height has to be reapplied after
// a live backend switch; the text is measured in the active screen's units.
void apply_metric_sizes(DemoState const &state) {
  auto metrics = screen.get_text_metrics();
  state.status->set_preferred_size(Dimension { 0, metrics->get_line_height() });
}

// The sample image source is relative, so the view needs a directory to
// resolve it against. The three candidates cover a run from the repository
// root, from the build directory and from a project-local build directory.
std::string find_sample_base_path() {
  for (auto const *candidate : { "tui++MarkdownDemo/assets", "../tui++MarkdownDemo/assets", "../../tui++MarkdownDemo/assets" }) {
    auto error = std::error_code { };
    if (std::filesystem::is_directory(candidate, error)) {
      return candidate;
    }
  }
  return { };
}

std::optional<std::string> read_file(std::filesystem::path const &path) {
  auto file = std::ifstream { path, std::ios::binary };
  if (not file) {
    return std::nullopt;
  }
  auto content = std::string { std::istreambuf_iterator<char> { file }, std::istreambuf_iterator<char> { } };
  if (file.bad()) {
    return std::nullopt;
  }
  return content;
}

// An item whose pick closes its popup and then runs `action`.
std::shared_ptr<MenuItem> add_item(const std::shared_ptr<Menu> &menu, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<MenuItem>(std::move(text), Char { mnemonic }) : make_component<MenuItem>(std::move(text));
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

// A click on a top-level menu opens its popup (closing every other menu's).
// A press on the menu whose popup is already open closes it immediately; the
// release must remember the press state because the menu's own release
// handling closes an open popup through the selection manager, which would
// otherwise make this wiring reopen it.
void wire_menu_popup_toggle(const std::shared_ptr<Menu> &menu, const std::initializer_list<std::shared_ptr<Menu>> &others) {
  auto weak_self = std::weak_ptr<Menu> { menu };
  auto weak_others = std::vector<std::weak_ptr<Menu>> { };
  weak_others.reserve(others.size());
  for (auto &&other : others) {
    weak_others.emplace_back(other);
  }
  auto open_at_press = std::make_shared<bool>(false);
  menu->add_listener([weak_self, weak_others, open_at_press](MousePressEvent &e) {
    auto self = weak_self.lock();
    if (not self) {
      return;
    }
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      *open_at_press = self->is_popup_menu_visible();
      if (*open_at_press) {
        self->set_popup_menu_visible(false);
        self->set_armed(true);
        self->repaint();
        e.consume();
      }
      return;
    }
    if (e.id != MousePressEvent::MOUSE_RELEASED) {
      return;
    }
    if (*open_at_press) {
      *open_at_press = false;
      e.consume();
      return;
    }
    if (not self->is_popup_menu_visible()) {
      for (auto &&weak_other : weak_others) {
        if (auto other = weak_other.lock()) {
          other->set_popup_menu_visible(false);
        }
      }
      self->set_popup_menu_visible(true);
    }
    self->set_armed(true);
    self->repaint();
    e.consume();
  });
}

MarkdownDemo build_markdown_demo(std::string_view backend, std::string markdown, std::string base_path, std::string note,
                                 std::shared_ptr<std::string> requested_backend,
                                 std::filesystem::path const &stream_path = { }, std::size_t stream_rate = 0,
                                 std::size_t stream_chunk = 0) {
  auto state = std::make_shared<DemoState>();
  state->backend = backend;
  state->note = std::move(note);

  auto frame = make_component<Frame>();
  state->frame = frame;
  frame->set_size(screen.get_size());
  frame->set_name("markdown demo frame");

  auto view = make_component<MarkdownView>();
  state->view = view;
  view->set_name("markdown view");
  view->set_base_path(std::move(base_path));

  auto pane = make_component<ScrollPane>();
  pane->set_name("markdown scroll pane");
  pane->set_viewport_view(view);
  frame->add(pane, BorderLayout::CENTER);

  auto status = make_component<StatusLine>();
  state->status = status;
  status->set_name("status line");
  apply_metric_sizes(*state);
  frame->add(status, BorderLayout::SOUTH);

  // The status owns the lambda and the state owns the status; a strong state
  // capture would close that loop and keep the whole demo alive.
  status->text = [weak_state = std::weak_ptr<DemoState> { state }] {
    auto state = weak_state.lock();
    return state ? status_text(*state) : std::string { };
  };
  view->on_link_activated = [weak_state = std::weak_ptr<DemoState> { state }](std::string const &target) {
    if (auto state = weak_state.lock()) {
      state->link = target;
      state->status->refresh();
    }
  };

  if (not stream_path.empty()) {
    state->reader = std::make_unique<StreamReader>(stream_path, stream_chunk, stream_rate);
    state->streaming = true;
    // A 40 ms tick keeps the paint cadence while bounding the work per frame.
    state->stream_timer = std::make_unique<Timer>(std::chrono::milliseconds(40), [weak_state = std::weak_ptr<DemoState> { state }] {
      if (auto state = weak_state.lock()) {
        pump_stream(*state);
      }
    });
    state->stream_timer->start();
    view->begin_markdown();
  } else {
    view->set_markdown(std::move(markdown));
  }

  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  add_item(file_menu, "Exit", 'X', [] {
    terminal.shutdown();
  });

  auto view_menu = make_component<Menu>("View");
  view_menu->set_mnemonic('V');
  auto laf_menu = laf::create_look_and_feel_menu(backend, [requested_backend](std::string next) {
    *requested_backend = std::move(next);
    terminal.shutdown();
  });
  state->laf_group = laf_menu.group;
  view_menu->add(laf_menu.menu);

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(view_menu);
  frame->set_menu_bar(menu_bar);
  menu_bar->set_name("menu bar");
  wire_menu_popup_toggle(file_menu, { view_menu });
  wire_menu_popup_toggle(view_menu, { file_menu });

  // A click on the document dismisses an open menu; the view still gets the
  // click for its link hit test.
  auto dismiss_menus = [file_menu, view_menu, laf = laf_menu.menu](MousePressEvent &e) {
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    for (auto &&menu : { file_menu, view_menu, laf }) {
      if (menu->is_popup_menu_visible()) {
        menu->set_popup_menu_visible(false);
      }
    }
  };
  view->add_listener(dismiss_menus);

  frame->set_visible(true);
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  status->refresh();
  return { frame, state };
}

int usage(const char *program) {
  std::fprintf(stderr,
               "usage: %s [text|sixel] [--log-events | --log-file F] [file]\n"
               "       %s [text|sixel] --stream [--rate BYTES] [--chunk BYTES] file\n"
               "\n"
               "Markdown demo for tui++. A Frame with a File/View menu bar and a\n"
               "one-line status panel shows one Markdown document in a ScrollPane:\n"
               "headings, inline styles, links, bullet and task lists, nested\n"
               "quotes, code, rules, a GFM table, basic HTML and a local image.\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "  --log-file F  write the event log to F\n"
               "  --record F    copy the exact bytes sent to the terminal into F\n"
               "  --stream      read the file slowly; render each complete line as it arrives\n"
               "  --rate N      stream throttle in bytes per second (default 131072)\n"
               "  --chunk N     stream read size in bytes (default 4096)\n"
               "  file          replace the built-in sample document (required with --stream)\n"
               "\n"
               "Arrow keys, Page Up/Down, Home/End and the wheel scroll; a click\n"
               "on a link reports its target on the status line. File > Exit\n"
               "quits (Ctrl+C too); View > Look and Feel switches the backend\n"
               "live.\n",
               program, program);
  return 1;
}

// The log file outlives the terminal object: main's locals are destroyed
// first, so the terminal's own shutdown lines still reach the file.
std::ostream &open_log_file(std::string const &path) {
  static auto stream = std::ofstream { };
  stream.open(path, std::ios::trunc);
  return stream;
}

// The recorded terminal stream is a replayable byte log (see
// Terminal::record_to), so it is opened in binary mode.
std::ostream &open_record_file(std::string const &path) {
  static auto stream = std::ofstream { };
  stream.open(path, std::ios::binary | std::ios::trunc);
  return stream;
}

} // namespace

int main(int argc, char *argv[]) {
  auto trace = false;
  auto stream = false;
  auto rate = std::size_t { 128 * 1024 };
  auto chunk = std::size_t { 4096 };
  auto log_path = std::string { };
  auto record_path = std::string { };
  auto backend = std::string { "text" };
  auto path = std::filesystem::path { };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      backend = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else if (arg == "--log-file" or arg == "--record") {
      if (i + 1 >= argc) {
        return usage(argv[0]);
      }
      auto const value = argv[++i];
      if (arg == "--log-file") {
        log_path = value;
        trace = true;
      } else {
        record_path = value;
      }
    } else if (arg == "--stream") {
      stream = true;
    } else if (arg == "--rate" or arg == "--chunk") {
      if (i + 1 >= argc) {
        return usage(argv[0]);
      }
      auto const value = std::size_t(std::strtoull(argv[++i], nullptr, 10));
      if (value == 0) {
        return usage(argv[0]);
      }
      (arg == "--rate" ? rate : chunk) = value;
    } else if (path.empty()) {
      path = std::filesystem::path { arg };
    } else {
      return usage(argv[0]);
    }
  }
  if (stream and path.empty()) {
    std::fprintf(stderr, "--stream reads a file: pass the path as the last argument\n");
    return usage(argv[0]);
  }

  if (trace) {
    if (log_path.empty()) {
      util::event_log = &std::cerr;
    } else {
      auto &file = open_log_file(log_path);
      if (not file) {
        std::fprintf(stderr, "cannot open the log file %s\n", log_path.c_str());
        return 1;
      }
      util::event_log = &file;
    }
    log_event_ln("[demo] event logging enabled (backend: " << backend << ')');
  }
  if (not record_path.empty()) {
    auto &record = open_record_file(record_path);
    if (not record) {
      std::fprintf(stderr, "cannot open the record file %s\n", record_path.c_str());
      return 1;
    }
    terminal.record_to(&record);
    log_event_ln("[demo] recording the terminal output to " << record_path);
  }

  // The built-in sample names its image relatively, so its base path is one of
  // the asset directories; a file argument switches the base path to the
  // file's directory. A file that cannot be read falls back to the sample (and
  // its asset directory) and leaves a note for the status line.
  auto markdown = std::string { SAMPLE_MARKDOWN };
  auto base_path = find_sample_base_path();
  auto label = std::string { "built-in sample" };
  auto note = std::string { };
  auto stream_path = std::filesystem::path { };
  if (stream) {
    auto parent = path.parent_path();
    base_path = parent.empty() ? "." : parent.string();
    stream_path = path;
    markdown.clear();
    label = path.string() + " (streaming)";
  } else if (not path.empty()) {
    auto sample_base_path = base_path;
    auto parent = path.parent_path();
    base_path = parent.empty() ? "." : parent.string();
    if (auto content = read_file(path)) {
      markdown = std::move(*content);
      label = path.string();
    } else {
      base_path = std::move(sample_base_path);
      note = "cannot read " + path.string() + " - showing the built-in sample";
    }
  }

  auto title_for = [&backend, &label] {
    return "tui++ Markdown demo (" + backend + ") - " + label;
  };

  terminal.set_type(backend);
  terminal.set_title(title_for());

  auto requested_backend = std::make_shared<std::string>();
  auto demo = build_markdown_demo(backend, std::move(markdown), std::move(base_path), std::move(note), requested_backend, stream_path, rate, chunk);

  for (;;) {
    terminal.run_event_loop();
    if (requested_backend->empty()) {
      break;
    }
    backend = *requested_backend;
    requested_backend->clear();
    terminal.set_type(backend);
    if (demo.state->streaming and demo.state->stream_timer) {
      // The new Screen has an empty timer list; register the pump again.
      demo.state->stream_timer->start();
    }
    demo.state->backend = backend;
    laf::update_ui_tree(*demo.frame);
    apply_metric_sizes(*demo.state);
    laf::reattach_frame(demo.frame);
    demo.state->view->request_focus(FocusEvent::Cause::ACTIVATION);
    demo.state->status->refresh();
    terminal.set_title(title_for());
  }
}
