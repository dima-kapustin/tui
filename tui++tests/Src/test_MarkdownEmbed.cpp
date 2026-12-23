// Exercises the MarkdownView embed block: the fenced embed plugin's inline and
// loaded documents, configurable size and caption, lazy loader timing and
// cache, scrollable content, and the maximize/restore caption glyph with the
// host view's scroll lock.
#include <tui++/BusyIndicator.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/MarkdownView.h>
#include <tui++/ScrollPane.h>
#include <tui++/Viewport.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/markdown/EmbedPlugin.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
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

void settle(std::shared_ptr<Frame> const &frame) {
  frame->validate();
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  frame->validate();
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  frame->validate();
}

struct EmbedCase {
  std::shared_ptr<Frame> frame = make_component<Frame>();
  std::shared_ptr<ScrollPane> pane = make_component<ScrollPane>();
  std::shared_ptr<MarkdownView> view = make_component<MarkdownView>();

  void build(Dimension size, markdown::EmbedOptions options) {
    frame->set_size(size);
    frame->add(pane);
    pane->set_viewport_view(view);
    view->add_block_plugin(markdown::create_embed_plugin(std::move(options)));
    frame->set_visible(true);
    settle(frame);
  }

  ~EmbedCase() {
    if (this->frame) {
      this->frame->set_visible(false);
    }
  }
};

std::string paragraph_text(int count) {
  auto text = std::string { };
  for (auto i = 0; i < count; ++i) {
    text += "paragraph " + std::to_string(i) + "\n\n";
  }
  return text;
}

std::shared_ptr<ScrollPane> embed_pane(std::shared_ptr<Component> const &embed) {
  return std::dynamic_pointer_cast<ScrollPane>(embed->get_component(0));
}

std::shared_ptr<MarkdownView> embed_document(std::shared_ptr<ScrollPane> const &pane) {
  return std::dynamic_pointer_cast<MarkdownView>(pane->get_viewport()->get_view());
}

// The caption's glyph sits between the caption padding and the right border.
void click_caption_glyph(std::shared_ptr<Component> const &embed, std::shared_ptr<Frame> const &frame) {
  auto const glyph_x = embed->get_width() - 5;
  auto press = MousePressEvent { embed, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), glyph_x + 1, 1, false };
  embed->dispatch_event(press);
  settle(frame);
}

// The cell a terminal reports for the middle of the caption glyph, centred on
// the glyph point and in frame coordinates.
Rectangle glyph_cell(std::shared_ptr<Frame> const &frame, std::shared_ptr<Component> const &embed, Dimension cell_size = { 1, 1 }) {
  auto const point = convert_point_from_screen(convert_point_to_screen(embed->get_width() - 4, 1, embed), frame);
  return { point.x - cell_size.width / 2, point.y - cell_size.height / 2, cell_size.width, cell_size.height };
}

// Routes a press through the window hit test as the mouse dispatcher does and
// returns the component that got it.
std::shared_ptr<Component> click_cell(std::shared_ptr<Frame> const &frame, Rectangle const &cell) {
  auto target = frame->get_mouse_event_target(cell);
  if (target) {
    auto const center = convert_point_to_screen(cell.x + cell.width / 2, cell.y + cell.height / 2, frame);
    auto const local = convert_point_from_screen(center, target);
    target->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), local.x, local.y, false);
    settle(frame);
  }
  return target;
}

std::string frame_paint() {
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  std::cout.rdbuf(old_cout);
  return capture.str();
}

void post_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code) {
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  frame->dispatch_event(*screen.get_event_queue().pop());
  settle(frame);
}

void test_embed_inline_and_scroll() {
  EmbedCase c;
  c.build({ 40, 12 }, { });
  c.view->set_markdown("```embed height=4 width=20 title=\"Notes\"\n# Embedded\n\nbody text\n```\n");
  settle(c.frame);
  CHECK(c.view->get_component_count() == 1);
  auto embed = c.view->get_component(0);
  // Content rows plus the caption row and the two border rows.
  CHECK(embed->get_height() == 4 + 1 + 2);
  CHECK(embed->get_width() == 20 + 2);
  auto pane = embed_pane(embed);
  CHECK(pane != nullptr);
  // The content pane starts below the top border and caption row inside the border.
  CHECK(pane->get_x() == 1);
  CHECK(pane->get_y() == 2);
  CHECK(pane->get_width() == 20);
  CHECK(pane->get_height() == 4);
  auto doc = embed_document(pane);
  CHECK(doc != nullptr);
  CHECK(doc->get_block_count() == 2);
  CHECK(not pane->vertical_bar_needed());
  auto const painted = frame_paint();
  CHECK(painted.find("Notes") != std::string::npos);
  CHECK(painted.find("[↑]") != std::string::npos);
  CHECK(painted.find("body text") != std::string::npos);

  // A document taller than the box scrolls inside it, and the wheel over the
  // document moves the embedded viewport rather than the host's.
  c.view->set_markdown("```embed height=3\n" + paragraph_text(30) + "```\n");
  settle(c.frame);
  CHECK(c.view->get_component_count() == 1);
  embed = c.view->get_component(0);
  pane = embed_pane(embed);
  doc = embed_document(pane);
  CHECK(doc != nullptr);
  CHECK(pane->vertical_bar_needed());
  doc->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 2, 1, 1);
  settle(c.frame);
  CHECK(pane->get_viewport()->get_view_position().y > 0);
  CHECK(c.pane->get_viewport()->get_view_position().y == 0);
}

void test_embed_lazy_load() {
  EmbedCase c;
  auto loads = 0;
  auto sources = std::vector<std::string> { };
  auto pending = std::function<void(std::string_view)> { };
  auto configured = 0;
  auto options = markdown::EmbedOptions { };
  options.loader = [&](std::string_view source, std::function<void(std::string_view)> complete) {
    ++loads;
    sources.emplace_back(source);
    pending = std::move(complete);
  };
  options.configure = [&](MarkdownView &) {
    ++configured;
  };
  c.build({ 40, 8 }, std::move(options));

  auto text = paragraph_text(20);
  text += "```embed source.md height=4 title=\"Lazy\"\n```\n";
  c.view->set_markdown(std::move(text));
  settle(c.frame);
  // The block is still below the measured and materialized window.
  CHECK(loads == 0);
  CHECK(c.view->get_component_count() == 0);

  auto viewport = c.pane->get_viewport();
  auto page = std::max(1, viewport->get_height());
  for (auto step = 0; step < 16 and loads == 0; ++step) {
    viewport->set_view_position(0, viewport->get_view_size().height - page);
    settle(c.frame);
  }
  CHECK(loads == 1);
  CHECK(sources.size() == 1 and sources[0] == "source.md");
  CHECK(c.view->get_component_count() == 1);
  auto embed = c.view->get_component(0);
  auto pane = embed_pane(embed);
  CHECK(pane != nullptr);
  CHECK(embed_document(pane) == nullptr);
  CHECK(std::dynamic_pointer_cast<BusyIndicator>(pane->get_viewport()->get_view()) != nullptr);
  CHECK(pending != nullptr);

  pending("# Loaded\n\nlazy body\n");
  pending = { };
  settle(c.frame);
  auto doc = embed_document(pane);
  CHECK(doc != nullptr);
  CHECK(doc->get_block_count() == 2);
  CHECK(configured == 1);

  // Leaving the window drops the child; returning reuses the cached text
  // without calling the loader again.
  viewport->set_view_position(0, 0);
  settle(c.frame);
  CHECK(c.view->get_component_count() == 0);
  for (auto step = 0; step < 16 and c.view->get_component_count() == 0; ++step) {
    viewport->set_view_position(0, viewport->get_view_size().height - page);
    settle(c.frame);
  }
  CHECK(c.view->get_component_count() == 1);
  CHECK(loads == 1);
  embed = c.view->get_component(0);
  pane = embed_pane(embed);
  doc = embed_document(pane);
  CHECK(doc != nullptr);
  CHECK(doc->get_block_count() == 2);

  // Replacing the document drops the block's cached content, so the next
  // materialization loads it again.
  c.view->set_markdown("```embed source.md height=4\n```\n");
  settle(c.frame);
  CHECK(loads == 2);
  CHECK(pending != nullptr);
  pending("done\n");
  pending = { };
  settle(c.frame);
  CHECK(c.view->get_component_count() == 1);
}

void test_embed_glyph_cell_hit() {
  EmbedCase c;
  c.build({ 40, 12 }, { });
  c.view->set_markdown("```embed height=4 title=\"Doc\"\nbody text\n```\n");
  settle(c.frame);
  CHECK(c.view->get_component_count() == 1);
  auto embed = c.view->get_component(0);
  auto block = *c.view->get_block_at(embed->get_y());
  // A reported cell can be taller than the caption row and sit off the cell
  // grid, so its lower part overlaps the content pane below the caption; the
  // cell's centre is on the glyph, which is the embed's own control.
  auto const cell = glyph_cell(c.frame, embed, { 3, 3 });
  CHECK(click_cell(c.frame, cell) == embed);
  CHECK(c.view->is_block_maximized(*block));
  CHECK(click_cell(c.frame, glyph_cell(c.frame, embed, { 3, 3 })) == embed);
  CHECK(not c.view->is_block_maximized(*block));
}

void test_embed_restore_through_hit_test() {
  EmbedCase c;
  c.build({ 40, 12 }, { });
  auto text = std::string { };
  text += "```embed height=4 title=\"First\"\nfirst body\n```\n\n";
  text += "```embed height=4 title=\"Second\"\nsecond body\n```\n";
  c.view->set_markdown(std::move(text));
  settle(c.frame);
  CHECK(c.view->get_component_count() == 2);
  auto embeds = std::vector<std::shared_ptr<Component>> { };
  for (std::size_t i = 0; i < c.view->get_component_count(); ++i) {
    embeds.push_back(c.view->get_component(i));
  }
  std::sort(embeds.begin(), embeds.end(), [](auto const &a, auto const &b) { return a->get_y() < b->get_y(); });
  auto first = embeds[0];
  auto second = embeds[1];
  auto const second_block = *c.view->get_block_at(second->get_y());
  auto const viewport = c.pane->get_viewport();
  // Scroll past the first row: the second's maximized viewport starts inside
  // the first embed's content, so the first's record and inner document sit
  // behind the maximized caption glyph.
  viewport->set_view_position(0, 1);
  settle(c.frame);
  CHECK(first->get_y() == 0 and second->get_y() >= 2);
  CHECK(click_cell(c.frame, glyph_cell(c.frame, second)) == second);
  CHECK(c.view->is_block_maximized(*second_block));
  CHECK(c.pane->is_scroll_locked());
  CHECK(second->get_y() == viewport->get_view_position().y);
  // The restore glyph's cell overlaps the first embed's inner document; the
  // maximized child is painted above it and must still take the press.
  CHECK(click_cell(c.frame, glyph_cell(c.frame, second)) == second);
  CHECK(not c.view->is_block_maximized(*second_block));
  CHECK(not c.pane->is_scroll_locked());
}

void test_embed_maximize_bars() {
  EmbedCase c;
  c.build({ 40, 12 }, { });
  auto text = std::string { "```embed height=2 title=\"Short\"\na\n\nb\n\nc\n```\n\n" };
  for (int i = 0; i < 30; ++i) {
    text += "tail paragraph " + std::to_string(i) + "\n\n";
  }
  c.view->set_markdown(std::move(text));
  settle(c.frame);
  CHECK(c.view->get_component_count() == 1);
  auto embed = c.view->get_component(0);
  auto block = *c.view->get_block_at(embed->get_y() + 1);
  auto bar = c.pane->get_vertical_scroll_bar();
  auto inner = embed_pane(embed);
  CHECK(c.pane->vertical_bar_needed());
  CHECK(bar->is_visible());
  CHECK(inner->vertical_bar_needed());

  // While the embed fills the viewport the host pane is locked and cannot
  // scroll, so its need-based bar hides; the embedded document fits the
  // maximized viewport, so its own bar hides too.
  CHECK(click_cell(c.frame, glyph_cell(c.frame, embed)) == embed);
  CHECK(c.view->is_block_maximized(*block));
  CHECK(c.pane->is_scroll_locked());
  CHECK(not c.pane->vertical_bar_needed());
  CHECK(not bar->is_visible());
  CHECK(not inner->vertical_bar_needed());

  CHECK(click_cell(c.frame, glyph_cell(c.frame, embed)) == embed);
  CHECK(not c.view->is_block_maximized(*block));
  CHECK(not c.pane->is_scroll_locked());
  CHECK(c.pane->vertical_bar_needed());
  CHECK(bar->is_visible());

  // An ALWAYS bar keeps its column while the pane is locked.
  c.pane->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_ALWAYS);
  settle(c.frame);
  CHECK(c.pane->vertical_bar_needed());
  CHECK(click_cell(c.frame, glyph_cell(c.frame, embed)) == embed);
  CHECK(c.view->is_block_maximized(*block));
  CHECK(c.pane->is_scroll_locked());
  CHECK(c.pane->vertical_bar_needed());
  CHECK(bar->is_visible());
  CHECK(click_cell(c.frame, glyph_cell(c.frame, embed)) == embed);
  CHECK(not c.view->is_block_maximized(*block));
  CHECK(c.pane->vertical_bar_needed());
  CHECK(bar->is_visible());
}

void test_embed_maximize() {
  EmbedCase c;
  c.build({ 40, 12 }, { });
  auto body = std::string { };
  for (auto i = 0; i < 30; ++i) {
    body += "embedded line " + std::to_string(i) + "\n\n";
  }
  auto text = "```embed height=4 title=\"Doc\"\n" + body + "```\n\n" + paragraph_text(40);
  c.view->set_markdown(std::move(text));
  settle(c.frame);
  CHECK(c.view->get_component_count() == 1);
  auto embed = c.view->get_component(0);
  auto const record_bounds = embed->get_bounds();
  CHECK(embed->get_height() == 7);
  auto block_opt = c.view->get_block_at(embed->get_y());
  CHECK(block_opt.has_value());
  auto block = *block_opt;
  auto viewport = c.pane->get_viewport();
  CHECK(viewport != nullptr);
  CHECK(frame_paint().find("[↑]") != std::string::npos);

  // A live UI reinstall keeps the glyph press and wheel listeners.
  laf::update_ui_tree(*embed);
  settle(c.frame);

  click_caption_glyph(embed, c.frame);
  CHECK(c.view->is_block_maximized(*block));
  CHECK(frame_paint().find("[↓]") != std::string::npos);
  CHECK(c.pane->is_scroll_locked());
  CHECK(c.view->get_component_z_order(embed) == 0);
  auto position = viewport->get_view_position();
  CHECK(embed->get_x() == position.x);
  CHECK(embed->get_y() == position.y);
  CHECK(embed->get_width() == viewport->get_width());
  CHECK(embed->get_height() == viewport->get_height());

  auto pane = embed_pane(embed);
  auto doc = embed_document(pane);
  CHECK(pane != nullptr);
  CHECK(doc != nullptr);
  CHECK(pane->vertical_bar_needed());

  // The embedded document scrolls on the wheel; the host does not move.
  auto const outer_y = viewport->get_view_position().y;
  doc->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 2, 1, 1);
  settle(c.frame);
  CHECK(pane->get_viewport()->get_view_position().y > 0);
  CHECK(viewport->get_view_position().y == outer_y);

  // A wheel over the caption also scrolls the embedded document.
  auto const inner_before = pane->get_viewport()->get_view_position().y;
  embed->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 2, 1, 1);
  settle(c.frame);
  CHECK(pane->get_viewport()->get_view_position().y > inner_before);
  CHECK(viewport->get_view_position().y == outer_y);

  // At the embedded document's limit the wheel is consumed and the host stays.
  // The nested view measures lazily, so wheel until the position settles.
  auto inner_limit = pane->get_viewport()->get_view_position().y;
  for (auto step = 0; step < 200; ++step) {
    inner_limit = pane->get_viewport()->get_view_position().y;
    doc->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 2, 1, 1);
    settle(c.frame);
    if (pane->get_viewport()->get_view_position().y == inner_limit) {
      break;
    }
  }
  doc->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 2, 1, 1);
  settle(c.frame);
  CHECK(pane->get_viewport()->get_view_position().y == inner_limit);
  CHECK(viewport->get_view_position().y == outer_y);

  // The host's scroll bar is inert: the wheel over it and a model move both
  // leave the viewport where it is.
  auto bar = c.pane->get_vertical_scroll_bar();
  CHECK(bar != nullptr);
  bar->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 0, 1, 1);
  settle(c.frame);
  CHECK(viewport->get_view_position().y == outer_y);
  bar->set_value(5);
  settle(c.frame);
  CHECK(viewport->get_view_position().y == outer_y);
  CHECK(bar->get_value() == outer_y);

  // Keys scroll the focused embedded document; the host's own scroll keys and
  // scroll_to_block do nothing while it is maximized.
  post_key(c.frame, KeyEvent::VK_PAGE_UP);
  CHECK(pane->get_viewport()->get_view_position().y < inner_limit);
  CHECK(viewport->get_view_position().y == outer_y);
  c.view->request_focus(FocusEvent::Cause::ACTIVATION);
  post_key(c.frame, KeyEvent::VK_PAGE_DOWN);
  CHECK(viewport->get_view_position().y == outer_y);
  c.view->scroll_to_block(block);
  settle(c.frame);
  CHECK(viewport->get_view_position().y == outer_y);

  // A viewport resize moves the maximized child to the new viewport rect.
  c.frame->set_size({ 30, 10 });
  settle(c.frame);
  position = viewport->get_view_position();
  CHECK(embed->get_x() == position.x);
  CHECK(embed->get_y() == position.y);
  CHECK(embed->get_width() == viewport->get_width());
  CHECK(embed->get_height() == viewport->get_height());

  // Restoring returns the block to its record bounds and unlocks the host.
  click_caption_glyph(embed, c.frame);
  CHECK(not c.view->is_block_maximized(*block));
  CHECK(not c.pane->is_scroll_locked());
  CHECK(embed->get_height() == record_bounds.height);
  c.view->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 2, 2, 1);
  settle(c.frame);
  CHECK(viewport->get_view_position().y > outer_y);

  // Replacing the document while maximized releases the lock.
  click_caption_glyph(embed, c.frame);
  CHECK(c.view->is_block_maximized(*block));
  CHECK(c.pane->is_scroll_locked());
  c.view->set_markdown(paragraph_text(40));
  settle(c.frame);
  CHECK(not c.pane->is_scroll_locked());
  c.view->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 2, 2, 1);
  settle(c.frame);
  CHECK(viewport->get_view_position().y > 0);
}

}

void test_MarkdownEmbed() {
  std::fprintf(stderr, "test_MarkdownEmbed: embed blocks, lazy loading, caption and maximize\n");
  terminal.set_type("text");
  test_embed_inline_and_scroll();
  test_embed_lazy_load();
  test_embed_glyph_cell_hit();
  test_embed_restore_through_hit_test();
  test_embed_maximize_bars();
  test_embed_maximize();
}
