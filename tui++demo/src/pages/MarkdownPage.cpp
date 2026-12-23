// The Markdown page: a SplitPane whose trailing side is a ScrollPane holding
// the MarkdownView, with a one-line status panel under it. The built-in sample
// covers H1/H2/H3 headings, bold/italic/strike/inline code/link spans, bullet
// and task lists, a nested quote, a fenced code block, a thematic break, a GFM
// table, collapsible `<details>` blocks, basic HTML (h2/b/a), a local BMP image
// and an inline effect fence when tui++effects is linked. File > Open loads a
// document and resolves its relative images against
// the file's directory. An activated link hands its target to the status line;
// a '#fragment' link matching a heading scrolls to it instead. A right press
// (or Shift+F10) opens the view's context menu: Copy, Copy Block, Select
// Block, Collapse/Expand and Select All, plus the application's Copy Context
// (Copy Selection with a selection) and Copy Link rows built on context_text
// and context_link.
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
// View > Stream file reads the open file on a worker thread and feeds it to
// the view in 4 KiB chunks at 128 KiB/s. The view paints every complete line
// as it arrives and follows the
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

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/Clipboard.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/MarkdownPopupMenu.h>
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
#include <tui++/markdown/EmbedPlugin.h>
#include <tui++/markdown/Outline.h>
#if defined(TUI_DEMO_EFFECTS)
#include <tui++/effects/MarkdownPlugin.h>
#endif
#if defined(TUI_DEMO_MERMAID)
#include <tui++/mermaid/MermaidPlugin.h>
#endif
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

namespace tui::demo {
namespace {

constexpr auto SAMPLE_MARKDOWN = std::string_view { R"markdown(# tui++ MarkdownView

A paragraph with **bold**, *italic*, ~~struck~~ and `inline code` text plus a
[demo link](https://example.com) that the status line reports when clicked.
// A `<details>` block is collapsible: click its summary row or use the context
// menu's Collapse/Expand row; `<details open>` starts expanded.

## Table of contents

- [Inline styles](#inline-styles)
- [Chat roles](#chat-roles)
- [Lists](#lists)
- [Quotes](#quotes)
- [Code](#code)
- [Diagrams](#diagrams)
- [Effects](#effects)
- [Tables](#tables)
- [Details](#details)
- [Basic HTML](#basic-html)
- [Image](#image)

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

### Diagrams

A ```mermaid fence is claimed by the mermaid block plugin: the diagram draws
in place of the code block, and copy still writes the fence's source.

```mermaid
flowchart TD
  A[Start] --> B{Is it?}
  B -->|yes| C[Run]
  B -->|no| D[Stop]
  subgraph loop[Retry loop]
    C -.-> E((Again))
    E --> B
  end
```

```mermaid
sequenceDiagram
  participant A as Alice
  participant B as Bob
  A->>+B: Hello Bob
  B-->>-A: Hi Alice
  Note over A,B: a note
  alt is well
    A->>B: good
  else is sick
    A->>B: not good
  end
```

```mermaid
gantt
  title A release plan
  dateFormat YYYY-MM-DD
  section Build
    Core           :a1, 2024-01-01, 10d
    Plugins        :after a1, 8d
  section Ship
    Milestone      : milestone, 2024-01-20, 0d
    Review         : crit, active, 2024-01-20, 5d
```

```mermaid
pie showData
  title Diagram families
  "Graph" : 8
  "Sequence" : 4
  "Charts" : 7
```

```mermaid
mindmap
  root((mermaid))
    Graph family
      flowchart
      classDiagram
    Scene family
      sequenceDiagram
      gantt
      pie
```

---

### Tables

| Component | Purpose | Notes | Status | Owner |
| --- | --- | --- | --- | --- |
| MarkdownView | Lays out headings, paragraphs, lists, quotes and code | Wraps paragraphs and list items to the viewport width | Ready | UI team |
| ScrollPane | Provides the vertical scroll bar and the viewport | The markdown view tracks the viewport width, so the pane only adds the bars | Ready | UI team |
| Table | Paints a GFM table as a real Table child | Header cells and body cells wrap inside their columns at any width | Ready | UI team |
| Image | Draws a local BMP through the sixel screen | The image resolves against the base path and scales to the viewport | Ready | Graphics team |

## Embed blocks

```embed height=6 title="Embedded note"
### Embedded document

The block scrolls when its document is taller than `height`.

- one item
- another item
- third item
- fourth item
- fifth item
- sixth item
- seventh item
```

```embed demo.lazy height=5 title="Loaded on demand"
```

## Effects

A ```effect fence names a TTE effect and plays it over the fence body when the
block paints; the text below is a `TextEffectView` owned by the block plugin.

```effect matrix order=center_out duration=1600 seed=7
T U I + +   E F F E C T S
37 TTE text effects inline
opacity, colour and noise
```

## Details

<details>
<summary>Collapsed by default</summary>

A details body can hold Markdown:

- a bullet
- `inline code`

</details>

<details open class="owner">
<summary>Open **owner** block</summary>

A classed details block reuses the role bubble.

</details>

<details>
<summary>Lazy-loaded body</summary>
</details>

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
  std::weak_ptr<Component> page;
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
  std::weak_ptr<CheckBoxMenuItem> outline_toggle;
  bool outline_visible = false;
  bool outline_initialized = false;
  // Guards the tree-to-view and view-to-tree notifications against each
  // other; both dispatch synchronously.
  bool outline_syncing = false;
  std::string backend;
  std::string link;
  std::string note;
  // The slow-source reader and the dispatch-thread pump that feeds the view.
  std::unique_ptr<StreamReader> reader;
  std::unique_ptr<Timer> stream_timer;
  std::size_t streamed_bytes = 0;
  bool streaming = false;
  // The lazy details sample: the listener defers the open and a timer supplies
  // the body so the busy row animates in place.
  std::unique_ptr<Timer> lazy_timer;
  std::function<void(std::string_view)> lazy_complete;
  bool lazy_loading = false;
  int lazy_ticks = 0;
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

// The status line is one row: a multiline context block is collapsed to one
// line before it is shown there.
std::string one_line(std::string text) {
  for (auto &c : text) {
    if (c == '\n' or c == '\r' or c == '\t') {
      c = ' ';
    }
  }
  return text;
}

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
    case markdown::OutlineKind::DETAILS:
      return node.title.empty() ? "Details" : node.title;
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
  auto toggle = state.outline_toggle.lock();
  auto visible = toggle and toggle->is_selected();
  if (visible == state.outline_visible) {
    return;
  }
  state.outline_visible = visible;
  if (not visible) {
    state.split->set_left_component({ });
    state.view->request_focus(FocusEvent::Cause::ACTIVATION);
    if (auto page = state.page.lock()) {
      page->validate();
    }
    return;
  }
  rebuild_outline(state);
  state.split->set_left_component(state.outline_panel);
  if (not state.outline_initialized) {
    state.outline_initialized = true;
    state.split->set_divider_location(28 * screen.get_text_metrics()->get_char_width('M'));
  }
  if (auto page = state.page.lock()) {
    page->validate();
  }
  state.view->request_focus(FocusEvent::Cause::ACTIVATION);
  state.status->refresh();
}

// The sample image source is relative, so the view needs a directory to
// resolve it against. The three candidates cover a run from the repository
// root, from the build directory and from a project-local build directory.
std::string find_sample_base_path() {
  for (auto const *candidate : { "tui++demo/assets", "../tui++demo/assets", "../../tui++demo/assets", "assets" }) {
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

void build_markdown_content(DemoPage &page, std::shared_ptr<DemoState> const &state, std::string markdown, std::string base_path) {
  auto &frame = page;
  frame.set_name("markdown page");
  state->page = std::static_pointer_cast<Component>(page.shared_from_this());

  auto view = make_component<MarkdownView>();
  state->view = view;
  view->set_name("markdown view");
  auto const embed_base = base_path;
  view->set_base_path(std::move(base_path));
#if defined(TUI_DEMO_MERMAID)
  view->add_block_plugin(mermaid::create_mermaid_plugin());
#endif
#if defined(TUI_DEMO_EFFECTS)
  view->add_block_plugin(effects::create_markdown_effect_plugin());
#endif

  // Embed blocks: an inline fence renders its own body; a fence naming a
  // source resolves it through the loader when the block enters the window.
  auto embed_options = markdown::EmbedOptions { };
  embed_options.loader = [](std::string_view source, std::function<void(std::string_view)> complete) {
    auto text = std::string { "Loaded from **" } + std::string { source } + "**:\n\n";
    for (auto i = 0; i < 24; ++i) {
      text += "- embedded line " + std::to_string(i) + "\n";
    }
    complete(text);
  };
  embed_options.configure = [weak_state = std::weak_ptr<DemoState> { state }, embed_base](MarkdownView &nested) {
    nested.set_base_path(embed_base);
    nested.set_link_handler([weak_state](std::string_view target) {
      auto state = weak_state.lock();
      if (not state) {
        return false;
      }
      state->link = std::string { target };
      state->status->refresh();
      return true;
    });
  };
  view->add_block_plugin(markdown::create_embed_plugin(std::move(embed_options)));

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
  frame.add(split, BorderLayout::CENTER);

  auto status = make_component<StatusLine>();
  state->status = status;
  status->set_name("status line");
  apply_metric_sizes(*state);
  frame.add(status, BorderLayout::SOUTH);

  // The status owns the lambda and the state owns the status; a strong state
  // capture would close that loop and keep the whole demo alive.
  status->text = [weak_state = std::weak_ptr<DemoState> { state }] {
    auto state = weak_state.lock();
    return state ? status_text(*state) : std::string { };
  };
  view->set_osc8_links(true);
  view->set_link_activation(MarkdownView::LinkActivation::CLICK);
  view->set_link_handler([weak_state = std::weak_ptr<DemoState> { state }](std::string_view target) {
    auto state = weak_state.lock();
    if (not state) {
      return false;
    }
    state->link = std::string { target };
    state->status->refresh();
    return true;
  });

  // The application's rows join the built-in menu through add_action: Copy
  // Context copies the selected text or block under the trigger, swapping its
  // label with the selection; Copy Link copies the link target under it.
  auto menu = create_markdown_popup_menu(view);
  menu->add_separator();
  menu->add_action("Copy Context",
      [](MarkdownView const &view) { return not view.context_text().empty(); },
      [weak_state = std::weak_ptr<DemoState> { state }](MarkdownView &view) {
        auto text = view.context_text();
        Clipboard::set_text(text);
        if (auto state = weak_state.lock()) {
          state->link.clear();
          state->note = "copied context: " + one_line(text);
          state->status->refresh();
        }
      },
      [](MarkdownView const &view) {
        return view.has_selection() ? std::string("Copy Selection") : std::string("Copy Context");
      });
  menu->add_action("Copy Link",
      [](MarkdownView const &view) { return not view.context_link().empty(); },
      [weak_state = std::weak_ptr<DemoState> { state }](MarkdownView &view) {
        auto link = view.context_link();
        Clipboard::set_text(link);
        if (auto state = weak_state.lock()) {
          state->link = std::move(link);
          state->note.clear();
          state->status->refresh();
        }
      });
  view->set_component_popup_menu(menu);

  // The lazy details sample: an opening whose body is absent claims the open,
  // then a timer supplies the body after the busy row has been visible.
  view->add_listener([weak_state = std::weak_ptr<DemoState> { state }](DetailsOpenEvent &e) {
    auto state = weak_state.lock();
    if (not state or e.block->kind != markdown::Block::Kind::DETAILS or not e.block->children.empty()) {
      return;
    }
    auto summary = std::string { };
    for (auto const &span : e.block->spans) {
      summary += span.text;
    }
    if (summary != "Lazy-loaded body") {
      return;
    }
    auto complete = e.defer();
    if (not complete or state->lazy_loading) {
      return;
    }
    state->lazy_complete = std::move(complete);
    state->lazy_loading = true;
    state->lazy_ticks = 0;
    if (not state->lazy_timer) {
      state->lazy_timer = std::make_unique<Timer>(std::chrono::milliseconds(50), [weak_state] {
        auto state = weak_state.lock();
        if (not state or not state->lazy_loading or ++state->lazy_ticks < 12) {
          return;
        }
        state->lazy_loading = false;
        if (state->lazy_timer) {
          state->lazy_timer->stop();
        }
        auto complete = std::move(state->lazy_complete);
        if (complete) {
          complete("Loaded **lazily** when the summary was opened.\n\n- fetched in the background\n- shown in place");
        }
      });
    }
    state->lazy_timer->start();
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

  view->set_markdown(std::move(markdown));

}

class MarkdownPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Markdown";
  }

  std::vector<std::string> description() const override {
    return {
      "MarkdownView: headings, inline styles, links, tables, quotes and images,",
      "with a table of contents and an outline tree. File > Open loads a document;",
      "View > Stream feeds it.",
    };
  }

  std::optional<OpenRequest> get_open_request() const override {
    return OpenRequest { "Open Markdown file", "Markdown files", { "md", "markdown", "txt" } };
  }

  void open_file(std::filesystem::path const &path) override {
    auto content = read_file(path);
    if (not content) {
      if (this->state) {
        this->state->note = "cannot read " + path.string();
        this->state->status->refresh();
      }
      return;
    }
    set_streaming(false);
    this->path = path;
    if (this->state) {
      auto parent = path.parent_path();
      this->state->view->set_base_path(parent.empty() ? "." : parent.string());
      this->state->view->set_markdown(std::move(*content));
      this->state->note = path.string();
      if (this->state->outline_visible) {
        rebuild_outline(*this->state);
      }
      this->state->status->refresh();
    }
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto view = make_component<Menu>("View");
    view->set_mnemonic('V');
    if (this->state) {
      this->state->outline_toggle = demo::add_check_item(view, "Outline", 'O', this->state->outline_visible, [this](bool) {
        if (this->state) {
          toggle_outline(*this->state);
        }
      });
    }
    add_item(view, "Refresh outline", 'R', [this] {
      if (this->state and this->state->outline_visible) {
        rebuild_outline(*this->state);
      }
    });
    view->add_separator();
    demo::add_check_item(view, "Stream file", 'S', this->state and this->state->streaming, [this](bool selected) {
      set_streaming(selected);
    });
    return { view };
  }

  void activate() override {
    if (this->state and this->state->streaming and this->state->stream_timer) {
      this->state->stream_timer->start();
    }
  }

  void deactivate() override {
    if (this->state and this->state->stream_timer) {
      this->state->stream_timer->stop();
    }
    if (this->state and this->state->lazy_timer) {
      this->state->lazy_timer->stop();
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->state = std::make_shared<DemoState>();
    this->state->backend = get_backend();
    auto base_path = find_sample_base_path();
    build_markdown_content(*this, this->state, std::string { SAMPLE_MARKDOWN }, std::move(base_path));
    this->state->status->refresh();
  }

  void apply_backend() override {
    if (this->state) {
      this->state->backend = get_backend();
      apply_metric_sizes(*this->state);
      this->state->status->refresh();
    }
  }

private:
  void set_streaming(bool on) {
    if (not this->state) {
      return;
    }
    if (not on) {
      if (this->state->stream_timer) {
        this->state->stream_timer->stop();
      }
      if (this->state->lazy_timer) {
        this->state->lazy_timer->stop();
      }
      this->state->lazy_loading = false;
      this->state->lazy_complete = { };
      this->state->reader.reset();
      this->state->streaming = false;
      if (this->state->view) {
        this->state->view->finish_markdown();
      }
      this->state->status->refresh();
      return;
    }
    if (this->path.empty()) {
      this->state->note = "open a file to stream it";
      this->state->status->refresh();
      return;
    }
    this->state->reader = std::make_unique<StreamReader>(this->path, 4096, 128 * 1024);
    this->state->streaming = true;
    this->state->view->begin_markdown();
    auto weak_state = std::weak_ptr<DemoState> { this->state };
    this->state->stream_timer = std::make_unique<Timer>(std::chrono::milliseconds(40), [weak_state] {
      if (auto state = weak_state.lock()) {
        pump_stream(*state);
      }
    });
    this->state->stream_timer->start();
    this->state->status->refresh();
  }

  std::shared_ptr<DemoState> state;
  std::filesystem::path path;
};

}

std::shared_ptr<DemoPage> make_markdown_page() {
  return make_component<MarkdownPage>();
}

}
