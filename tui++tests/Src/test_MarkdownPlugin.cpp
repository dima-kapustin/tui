// Exercises the MarkdownView block-plugin API with a fake plugin: a fence the
// plugin claims becomes a measured child view, a fence it declines stays a
// code block, copy keeps the fence source, scrolling the block out of the
// render window removes the child and scrolling back restores it, and a
// stream re-parse that reuses the block's address re-parses its content.
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/MarkdownView.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Viewport.h>

#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

struct FakeState {
  int parses = 0;
  int views = 0;
};

// One parsed fake block: as many rows as the fence has lines, ten cells wide.
class FakeContent final: public markdown::BlockContent {
  int lines;
  std::shared_ptr<FakeState> state;

public:
  FakeContent(int lines, std::shared_ptr<FakeState> state) :
      lines(lines), state(std::move(state)) {
  }

  Dimension get_preferred_size(int available_width) const override {
    return { std::min(10, std::max(1, available_width)), this->lines + 2 };
  }

  std::shared_ptr<Component> create_view() const override {
    ++this->state->views;
    return make_component<Panel>();
  }
};

// Claims fences whose info word is `fake`; a fence line containing `bad`
// declines so the block falls back to code.
class FakePlugin final: public markdown::BlockPlugin {
  std::shared_ptr<FakeState> state;

public:
  explicit FakePlugin(std::shared_ptr<FakeState> state) :
      state(std::move(state)) {
  }

  bool handles(markdown::Block const &block) const override {
    if (block.kind != markdown::Block::Kind::CODE) {
      return false;
    }
    auto const info = std::string_view(block.info);
    auto const space = info.find_first_of(" \t");
    auto const word = space == std::string_view::npos ? info : info.substr(0, space);
    return word == "fake";
  }

  std::shared_ptr<markdown::BlockContent const> parse(markdown::Block const &block) const override {
    ++this->state->parses;
    for (auto const &line : block.code_lines) {
      if (line.find("bad") != std::string::npos) {
        return { };
      }
    }
    return std::make_shared<FakeContent>(int(std::max<std::size_t>(1, block.code_lines.size())), this->state);
  }
};

}

void test_MarkdownPlugin() {
  std::fprintf(stderr, "test_MarkdownPlugin: block plugin children, copy, fallback and windowing\n");
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto view = make_component<MarkdownView>();
  pane->set_viewport_view(view);
  frame->set_visible(true);
  auto settle = [&] {
    frame->validate();
    while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    }
    frame->validate();
  };

  // Without a plugin the fence is an ordinary code block.
  view->set_markdown("```fake\nalpha\nbeta\n```\n");
  settle();
  CHECK(view->get_block_count() == 1);
  CHECK(view->get_component_count() == 0);
  auto const code_height = view->get_preferred_size().height;

  auto state = std::make_shared<FakeState>();
  auto plugin = std::make_shared<FakePlugin>(state);
  view->add_block_plugin(plugin);
  settle();
  CHECK(view->get_component_count() == 1);
  auto child = view->get_component(0);
  CHECK(child != nullptr);
  // The content measured ten cells wide and lines + 2 rows tall; the layout
  // reserved that height in place of the code block's own rows.
  CHECK(child->get_height() == 4);
  CHECK(child->get_width() <= 10);
  CHECK(view->get_preferred_size().height != code_height);
  CHECK(state->views == 1);

  // Copy writes the fence's source, diagram block included.
  view->select_all();
  view->copy();
  auto const copied = Clipboard::get_text();
  CHECK(copied.find("alpha") != std::string::npos);
  CHECK(copied.find("beta") != std::string::npos);

  // A fence the plugin declines stays a code block with no child.
  view->set_markdown("```fake\nthis is bad\n```\n");
  settle();
  CHECK(view->get_component_count() == 0);
  auto const declined_height = view->get_preferred_size().height;
  CHECK(declined_height == 1);

  // A stream re-parse of the open tail (the block keeps its address) re-runs
  // the plugin when the content grows, so the reserved height follows it.
  auto const parses_before = state->parses;
  view->begin_markdown();
  view->append_markdown("```fake\none\n");
  settle();
  CHECK(view->get_block_count() == 1);
  CHECK(view->get_component_count() == 1);
  CHECK(view->get_component(0)->get_height() == 3);
  view->append_markdown("two\n```\n");
  settle();
  CHECK(state->parses > parses_before);
  CHECK(view->get_block_count() == 1);
  CHECK(view->get_component_count() == 1);
  CHECK(view->get_component(0)->get_height() == 4);

  // Scrolling the block out of the render window removes its child; scrolling
  // back recreates it.
  auto document = std::string("```fake\nalpha\nbeta\n```\n\n");
  for (auto i = 0; i < 60; ++i) {
    document += "Paragraph " + std::to_string(i) + " with a single line of text.\n\n";
  }
  view->set_markdown(document);
  settle();
  CHECK(view->get_component_count() == 1);
  auto viewport = pane->get_viewport();
  CHECK(viewport != nullptr);
  auto const page = std::max(1, viewport->get_height());
  // The lazy measure grows the document height as the view scrolls, so the
  // jump to the end runs once per measure frontier.
  for (auto step = 0; step < 4; ++step) {
    viewport->set_view_position(0, viewport->get_view_size().height - page);
    settle();
  }
  CHECK(view->get_component_count() == 0);
  viewport->set_view_position(0, 0);
  settle();
  CHECK(view->get_component_count() == 1);

  // Removing the plugin turns the block back into code.
  view->remove_block_plugin(plugin.get());
  settle();
  CHECK(view->get_component_count() == 0);

  // Clearing the document drops the children.
  view->add_block_plugin(plugin);
  view->set_markdown("```fake\nalpha\n```\n");
  settle();
  CHECK(view->get_component_count() == 1);
  view->set_markdown("plain text\n");
  settle();
  CHECK(view->get_component_count() == 0);

  frame->set_visible(false);
}
