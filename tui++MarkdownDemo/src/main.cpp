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
// under a SplitPane whose trailing side is a ScrollPane holding the
// MarkdownView. The built-in sample covers H1/H2/H3 headings,
// bold/italic/strike/inline code/link spans, bullet and task lists, a nested
// quote, a fenced code block, a thematic break, a GFM table wide enough to
// wrap in an 80-100 column window, basic HTML (h2/b/a) and a local BMP image
// (`example.bmp`, resolved against the demo's assets directory or, for a file
// argument, the file's directory). An activated link hands its target to the
// status line. File > Exit or Ctrl+C quits; View > Look and Feel switches the
// backend live without restarting the program. A right press (or Shift+F10)
// opens the view's context menu: Copy, Select Block (the whole block under the
// pointer) and Select All.
//
// View > Outline puts the document's full hierarchy in the split's leading
// side: heading sections nest by level and quotes, lists and items keep their
// children. Selecting a node scrolls the view so that block sits at the top;
// scrolling the view selects the block at the top in the tree. The divider
// drags, its one-touch arrows collapse either side, and the resize weight
// gives a grown window to the document. The tree is a snapshot rebuilt when it
// is shown, on View > Refresh outline, and when a stream finishes (a rebuild
// per appended chunk would be quadratic).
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
#include <tui++/CheckBoxMenuItem.h>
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
#include <tui++/SplitPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/Timer.h>
#include <tui++/Tree.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/TreeSelectionEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/markdown/Outline.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/DefaultTreeModel.h>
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
#include <unordered_map>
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
that is long enough to wrap at a narrow viewport width. A role label can carry a
class too: [you:]{.owner}.

### Chat roles

> [!NOTE]
> A callout's title comes from its marker, not from a translation bundle.

::: owner
**you:** This turn is a fenced div with the owner role class.

> Its quote inherits the owner colors and shrinks to the text.
:::

::: assistant
**pda:** Another participant gets its own class and color.
:::

### Lists

- First bullet with **bold** text
- Second bullet with a [link](https://example.com/list)
- Third bullet with `code`

- [x] Renders a checked task
- [ ] Renders an open task
- [x] Wraps a long task item at the viewport width

### Quotes

> The outer quote shows the gutter bar and its bubbled background.
>
> > The nested quote sits inside it with its own bar and bubble.
>
> Back at the outer level with **bold** text.

### Code

```cpp
// Syntax tokens paint through the theme.
constexpr auto width = 40;
auto view = make_component<MarkdownView>();
view->set_base_path("assets");
view->set_markdown(source);
view->select_all();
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
  std::shared_ptr<ScrollPane> pane;
  std::shared_ptr<StatusLine> status;
  // The outline pane: a Tree of the document hierarchy beside the view,
  // separated by a draggable SplitPane divider. The maps translate between
  // the tree nodes and the parser's blocks; both directions of the sync use
  // them. The outline is a snapshot rebuilt on demand and when the stream
  // completes.
  std::shared_ptr<SplitPane> split;
  std::shared_ptr<Panel> outline_panel;
  std::shared_ptr<Tree> outline_tree;
  std::shared_ptr<DefaultTreeModel> outline_model;
  std::unordered_map<markdown::Block const *, std::shared_ptr<DefaultMutableTreeNode>> outline_nodes;
  std::unordered_map<TreeNode const *, markdown::Block const *> outline_blocks;
  std::shared_ptr<CheckBoxMenuItem> outline_toggle;
  bool outline_visible = false;
  bool outline_initialized = false;
  // Guards the tree-to-view and view-to-tree notifications against each
  // other; both dispatch synchronously.
  bool outline_syncing = false;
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

void rebuild_outline(DemoState &state);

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
    // The outline is a snapshot; a running stream does not rebuild it per
    // append (that would be quadratic). It catches up when the file ends.
    if (state.outline_visible) {
      rebuild_outline(state);
    }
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
  // The divider location is expressed in the screen's units, so a backend
  // switch recomputes it; the outline keeps a 28-column default width.
  if (state.split and state.outline_visible) {
    state.split->set_divider_location(28 * metrics->get_char_width('M'));
  }
}

std::string outline_label(markdown::OutlineNode const &node) {
  switch (node.kind) {
    case markdown::OutlineKind::SECTION:
      return node.title.empty() ? "Heading" : node.title;
    case markdown::OutlineKind::PARAGRAPH:
      return node.title.empty() ? "Paragraph" : node.title;
    case markdown::OutlineKind::ITEM:
      return node.title.empty() ? "Item" : node.title;
    case markdown::OutlineKind::CODE:
      return node.title.empty() ? "Code" : "Code: " + node.title;
    case markdown::OutlineKind::QUOTE:
      return "Quote";
    case markdown::OutlineKind::LIST:
      return "List";
    case markdown::OutlineKind::RULE:
      return "Rule";
    case markdown::OutlineKind::TABLE:
      return node.title.empty() ? "Table" : "Table: " + node.title;
    case markdown::OutlineKind::IMAGE:
      return node.title.empty() ? "Image" : "Image: " + node.title;
    case markdown::OutlineKind::DIV:
      return node.title;
  }
  return node.title;
}

void add_outline_nodes(DemoState &state, std::vector<markdown::OutlineNode> const &nodes, std::shared_ptr<DefaultMutableTreeNode> const &parent) {
  for (auto const &node : nodes) {
    auto child = make_tree_node(outline_label(node));
    parent->add(child);
    if (node.block) {
      state.outline_nodes[node.block] = child;
      state.outline_blocks[child.get()] = node.block;
    }
    add_outline_nodes(state, node.children, child);
  }
}

// Selects the tree node for `block`, opens its ancestors and brings the row
// into view. The caller owns the sync guard.
void select_outline_block(DemoState &state, markdown::Block const *block) {
  auto found = state.outline_nodes.find(block);
  if (found == state.outline_nodes.end()) {
    return;
  }
  auto node = found->second;
  auto tree = state.outline_tree;
  for (auto parent = node->get_parent(); parent; parent = parent->get_parent()) {
    if (not tree->is_expanded(parent)) {
      tree->set_expanded(parent, true);
    }
  }
  if (tree->get_selection_model()->get_selected_node() != node) {
    tree->get_selection_model()->set_selected_node(node);
  }
  auto row = tree->get_row_for_node(node);
  if (row >= 0) {
    tree->scroll_row_to_visible(size_t(row));
  }
}

// Builds the tree from the view's current blocks. A rebuild replaces every
// node (the model has no splice), so the selected and expanded blocks are
// restored by the parser blocks they stood for.
void rebuild_outline(DemoState &state) {
  auto tree = state.outline_tree;
  if (not tree) {
    return;
  }
  auto selected = static_cast<markdown::Block const *>(nullptr);
  if (auto node = tree->get_selection_model()->get_selected_node()) {
    if (auto found = state.outline_blocks.find(node.get()); found != state.outline_blocks.end()) {
      selected = found->second;
    }
  }
  auto expanded = std::vector<markdown::Block const *> { };
  for (auto row = size_t { 0 }; row < tree->get_row_count(); ++row) {
    auto node = tree->get_node_for_row(row);
    if (not node or not tree->is_expanded(node)) {
      continue;
    }
    if (auto found = state.outline_blocks.find(node.get()); found != state.outline_blocks.end()) {
      expanded.push_back(found->second);
    }
  }
  auto const first_build = state.outline_nodes.empty();

  state.outline_syncing = true;
  state.outline_nodes.clear();
  state.outline_blocks.clear();
  auto root = make_tree_node("Document");
  auto outline = state.view->build_outline();
  add_outline_nodes(state, outline.children, root);
  state.outline_model->set_root(root);
  tree->set_expanded(root, true);
  if (first_build) {
    // Open the top-level sections once, so the first headings' children show.
    for (auto index = size_t { 0 }; index < root->get_child_count(); ++index) {
      auto child = root->get_child(index);
      if (child and not child->is_leaf()) {
        tree->set_expanded(child, true);
      }
    }
  } else {
    for (auto *block : expanded) {
      if (auto found = state.outline_nodes.find(block); found != state.outline_nodes.end()) {
        tree->set_expanded(found->second, true);
      }
    }
  }
  if (selected) {
    select_outline_block(state, selected);
  }
  state.outline_syncing = false;
  state.status->refresh();
}

void toggle_outline(DemoState &state) {
  auto visible = state.outline_toggle and state.outline_toggle->is_selected();
  if (visible == state.outline_visible) {
    return;
  }
  state.outline_visible = visible;
  if (not visible) {
    state.split->set_left_component({ });
    state.view->request_focus(FocusEvent::Cause::ACTIVATION);
    state.frame->validate();
    return;
  }
  rebuild_outline(state);
  state.split->set_left_component(state.outline_panel);
  if (not state.outline_initialized) {
    state.outline_initialized = true;
    state.split->set_divider_location(28 * screen.get_text_metrics()->get_char_width('M'));
  }
  state.frame->validate();
  state.view->request_focus(FocusEvent::Cause::ACTIVATION);
  state.status->refresh();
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

// The theme directory for a backend: the nearest `.tui/laf/<backend>` above
// the working directory (the demos run from a build subdirectory).
std::filesystem::path find_theme_dir(std::string const &backend) {
  auto dir = std::filesystem::current_path();
  for (;;) {
    auto candidate = dir / ".tui" / "laf" / backend;
    if (std::filesystem::is_directory(candidate)) {
      return candidate;
    }
    if (not dir.has_parent_path() or dir == dir.parent_path()) {
      break;
    }
    dir = dir.parent_path();
  }
  return { };
}

std::string theme_path(std::string const &name, std::string const &backend) {
  auto dir = find_theme_dir(backend);
  if (dir.empty()) {
    return { };
  }
  auto path = dir / (name + ".tui");
  return std::filesystem::is_regular_file(path) ? path.string() : std::string { };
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

std::shared_ptr<CheckBoxMenuItem> add_check_item(const std::shared_ptr<Menu> &menu, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<CheckBoxMenuItem>(std::move(text), Char { mnemonic }) : make_component<CheckBoxMenuItem>(std::move(text));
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
  state->pane = pane;
  pane->set_name("markdown scroll pane");
  pane->set_viewport_view(view);
  // The split clamps the divider against both sides' minimums; a scroll
  // pane reports its preferred size as its minimum, which would squeeze the
  // outline away on a narrow window.
  pane->set_minimum_size(Dimension { 20, 1 });

  // The outline tree and its scrolling panel; the split shows it beside the
  // document when View > Outline is on. The panel has no layout of its own
  // until it is built here.
  auto outline_tree = make_component<Tree>();
  state->outline_tree = outline_tree;
  outline_tree->set_name("outline tree");
  state->outline_model = std::make_shared<DefaultTreeModel>();
  outline_tree->set_model(state->outline_model);
  auto outline_scroll = make_component<ScrollPane>();
  outline_scroll->set_name("outline scroll pane");
  outline_scroll->set_viewport_view(outline_tree);
  auto outline_panel = make_component<Panel>();
  state->outline_panel = outline_panel;
  outline_panel->set_name("outline panel");
  outline_panel->set_minimum_size(Dimension { 5, 1 });
  outline_panel->set_layout(std::make_shared<BorderLayout>());
  outline_panel->add(outline_scroll, BorderLayout::CENTER);

  // The split owns the document pane from the start; the left component is
  // added when the outline is shown. Its one-touch arrows collapse either
  // side, and the default resize weight gives a grown window to the document.
  auto split = make_component<SplitPane>();
  state->split = split;
  split->set_name("outline split pane");
  split->set_right_component(pane);
  split->set_one_touch_expandable(true);
  frame->add(split, BorderLayout::CENTER);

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
  view->set_osc8_links(true);
  view->set_link_handler([weak_state = std::weak_ptr<DemoState> { state }](std::string_view target) {
    auto state = weak_state.lock();
    if (not state) {
      return false;
    }
    state->link = std::string { target };
    state->status->refresh();
    return true;
  });

  // Tree -> view: picking a node jumps to its block and opts out of following
  // the stream, so the next append cannot pull the view away from the jump.
  outline_tree->get_selection_model()->add_listener([weak_state = std::weak_ptr<DemoState> { state }](TreeSelectionEvent &e) {
    auto state = weak_state.lock();
    if (not state or not state->outline_visible or state->outline_syncing or not e.new_node) {
      return;
    }
    auto found = state->outline_blocks.find(e.new_node.get());
    if (found == state->outline_blocks.end()) {
      return;
    }
    state->outline_syncing = true;
    state->view->set_auto_scroll(false);
    state->view->scroll_to_block(found->second);
    state->outline_syncing = false;
  });

  // View -> tree: the block at the top of the viewport selects its node. The
  // view fires ChangeEvent synchronously from a scroll, so the guard holds.
  view->add_listener([weak_state = std::weak_ptr<DemoState> { state }](ChangeEvent &) {
    auto state = weak_state.lock();
    if (not state or not state->outline_visible or state->outline_syncing) {
      return;
    }
    auto viewport = state->pane->get_viewport();
    if (not viewport) {
      return;
    }
    auto block = state->view->get_block_at(std::max(0, viewport->get_view_position().y));
    if (not block) {
      return;
    }
    if (auto found = state->outline_nodes.find(*block); found != state->outline_nodes.end()) {
      if (state->outline_tree->get_selection_model()->get_selected_node() == found->second) {
        return;
      }
      state->outline_syncing = true;
      select_outline_block(*state, *block);
      state->outline_syncing = false;
    }
  });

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
  view_menu->add_separator();
  state->outline_toggle = add_check_item(view_menu, "Outline", 'O', [weak_state = std::weak_ptr<DemoState> { state }] {
    if (auto state = weak_state.lock()) {
      toggle_outline(*state);
    }
  });
  add_item(view_menu, "Refresh outline", 'R', [weak_state = std::weak_ptr<DemoState> { state }] {
    if (auto state = weak_state.lock(); state and state->outline_visible) {
      rebuild_outline(*state);
    }
  });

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
  outline_tree->add_listener(dismiss_menus);

  frame->set_visible(true);
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  status->refresh();
  return { frame, state };
}

int usage(const char *program) {
  std::fprintf(stderr,
               "usage: %s [text|sixel] [--theme NAME] [--log-events | --log-file F] [file]\n"
               "       %s [text|sixel] --stream [--rate BYTES] [--chunk BYTES] file\n"
               "\n"
               "Markdown demo for tui++. A Frame with a File/View menu bar and a\n"
               "one-line status panel shows one Markdown document in a ScrollPane:\n"
               "headings, inline styles, links, role classes, a GitHub callout,\n"
               "bullet and task lists, nested quotes, code, rules, a GFM table,\n"
               "basic HTML and a local image.\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --theme N     load .tui/laf/<backend>/N.tui (default: built-in)\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "  --log-file F  write the event log to F\n"
               "  --record F    copy the exact bytes sent to the terminal into F\n"
               "  --stream      read the file slowly; render each complete line as it arrives\n"
               "  --rate N      stream throttle in bytes per second (default 131072)\n"
               "  --chunk N     stream read size in bytes (default 4096)\n"
               "  file          replace the built-in sample document (required with --stream)\n"
               "\n"
               "Arrow keys, Page Up/Down, Home/End and the wheel scroll; a drag\n"
               "selects text, Ctrl+Insert copies it and Ctrl+A selects all; a click\n"
               "on a link reports its target on the status line. File > Exit\n"
               "quits (Ctrl+C too); View > Look and Feel switches the backend\n"
               "live. View > Outline shows the document tree beside the view;\n"
               "clicking a node scrolls to it and scrolling the view follows in\n"
               "the tree. Drag the divider or use its one-touch arrows to\n"
               "resize or collapse a side.\n",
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
  auto theme_name = std::string { };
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
    } else if (arg == "--theme") {
      if (i + 1 >= argc) {
        return usage(argv[0]);
      }
      theme_name = argv[++i];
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

  auto load_theme = [&] {
    auto path = theme_name.empty() ? std::string { } : theme_path(theme_name, backend);
    if (not theme_name.empty() and path.empty()) {
      std::fprintf(stderr, "theme '%s' not found for the %s backend\n", theme_name.c_str(), backend.c_str());
    }
    screen.get_look_and_feel()->load_theme(path);
  };

  terminal.set_type(backend);
  load_theme();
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
    load_theme();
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
