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
//     MarkdownDemo [text|sixel] [--log-events] [file]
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
#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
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
};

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
                                 std::shared_ptr<std::string> requested_backend) {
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

  view->set_markdown(std::move(markdown));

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
               "usage: %s [text|sixel] [--log-events] [file]\n"
               "\n"
               "Markdown demo for tui++. A Frame with a File/View menu bar and a\n"
               "one-line status panel shows one Markdown document in a ScrollPane:\n"
               "headings, inline styles, links, bullet and task lists, nested\n"
               "quotes, code, rules, a GFM table, basic HTML and a local image.\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "  file          replace the built-in sample document\n"
               "\n"
               "Arrow keys, Page Up/Down, Home/End and the wheel scroll; a click\n"
               "on a link reports its target on the status line. File > Exit\n"
               "quits (Ctrl+C too); View > Look and Feel switches the backend\n"
               "live.\n",
               program);
  return 1;
}

} // namespace

int main(int argc, char *argv[]) {
  auto trace = false;
  auto backend = std::string { "text" };
  auto path = std::filesystem::path { };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      backend = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else if (path.empty()) {
      path = std::filesystem::path { arg };
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << backend << ')');
  }

  // The built-in sample names its image relatively, so its base path is one of
  // the asset directories; a file argument switches the base path to the
  // file's directory. A file that cannot be read falls back to the sample (and
  // its asset directory) and leaves a note for the status line.
  auto markdown = std::string { SAMPLE_MARKDOWN };
  auto base_path = find_sample_base_path();
  auto label = std::string { "built-in sample" };
  auto note = std::string { };
  if (not path.empty()) {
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
  auto demo = build_markdown_demo(backend, std::move(markdown), std::move(base_path), std::move(note), requested_backend);

  for (;;) {
    terminal.run_event_loop();
    if (requested_backend->empty()) {
      break;
    }
    backend = *requested_backend;
    requested_backend->clear();
    terminal.set_type(backend);
    demo.state->backend = backend;
    laf::update_ui_tree(*demo.frame);
    apply_metric_sizes(*demo.state);
    laf::reattach_frame(demo.frame);
    demo.state->view->request_focus(FocusEvent::Cause::ACTIVATION);
    demo.state->status->refresh();
    terminal.set_title(title_for());
  }
}
