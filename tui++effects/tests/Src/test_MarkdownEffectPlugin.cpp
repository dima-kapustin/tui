// Exercises the Markdown effect block plugin: an effect fence becomes a
// TextEffectView sized to its body, starts the named effect when painted,
// restores the final grid when the effect completes or the block leaves the
// render window, and leaves unknown effect names as code fences.
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/MarkdownView.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/effects/EffectManager.h>
#include <tui++/effects/MarkdownPlugin.h>
#include <tui++/effects/TextEffectView.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>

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

std::string frame_paint() {
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  screen.refresh();
  std::cout.rdbuf(old_cout);
  return capture.str();
}

}

void test_MarkdownEffectPlugin() {
  std::fprintf(stderr, "test_MarkdownEffectPlugin: effect fences, playback and cleanup\n");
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

  view->add_block_plugin(create_markdown_effect_plugin());
  view->set_markdown("```effect wipe order=right_to_left duration=120 seed=7\nABCD\nEFGH\n```\n");
  settle();
  CHECK(view->get_component_count() == 1);
  auto child = std::dynamic_pointer_cast<TextEffectView>(view->get_component(0));
  CHECK(child != nullptr);
  CHECK(child->get_width() == 4);
  CHECK(child->get_height() == 2);
  auto const &grid = child->get_grid();
  CHECK(grid.get_columns() == 4 and grid.get_rows() == 2);
  CHECK(not grid.at(0, 0).is_empty());
  CHECK(grid.at(0, 0).glyph.get_code() == U'A');
  auto const markdown_foreground = laf::LookAndFeel::get<std::optional<Color>>("MarkdownView.ForegroundColor");
  CHECK(markdown_foreground.has_value());
  CHECK(grid.at(0, 0).foreground == markdown_foreground);

  // Copy keeps the fence body even though the block renders a child view.
  view->select_all();
  view->copy();
  CHECK(Clipboard::get_text().find("ABCD") != std::string::npos);

  // The first paint starts the effect at progress 0, where wipe has not
  // revealed any row yet; the effect finishes and restores the final grid.
  (void)frame_paint();
  CHECK(EffectManager::single->is_running(child.get()));
  CHECK(child->get_grid().at(0, 0).is_empty());
  std::this_thread::sleep_for(std::chrono::milliseconds { 200 });
  screen.run_pending_timers();
  CHECK(not EffectManager::single->is_running(child.get()));
  CHECK(not child->get_grid().at(0, 0).is_empty());
  CHECK(child->get_grid().at(0, 0).glyph.get_code() == U'A');

  // Removing the block while a long effect runs stops the effect and restores
  // the final grid.
  view->set_markdown("```effect colorshift duration=60000\nAB\n```\n");
  settle();
  CHECK(view->get_component_count() == 1);
  auto slow = std::dynamic_pointer_cast<TextEffectView>(view->get_component(0));
  CHECK(slow != nullptr);
  (void)frame_paint();
  CHECK(EffectManager::single->is_running(slow.get()));
  view->set_markdown("plain text\n");
  settle();
  CHECK(view->get_component_count() == 0);
  CHECK(not EffectManager::single->is_running(slow.get()));
  CHECK(not slow->get_grid().at(0, 0).is_empty());
  CHECK(slow->get_grid().at(0, 0).glyph.get_code() == U'A');

  // An unknown effect name leaves the fence a code block with no child view.
  view->set_markdown("```effect not-an-effect\nAB\n```\n");
  settle();
  CHECK(view->get_component_count() == 0);

  frame->set_visible(false);
  settle();
  EffectManager::single->stop_all();
}
