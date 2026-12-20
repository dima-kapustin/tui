// Exercises the Markdown view on the text screen: preferred size, wrapping,
// every block kind, the Table child of a GFM table, OSC 8 links, press and
// hover link handling, image placeholders, basic HTML and a live look-and-feel
// re-measure. The sixel image path is exercised by the demo, not here.
#include <tui++/BusyIndicator.h>
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/Insets.h>
#include <tui++/MarkdownView.h>
#include <tui++/PopupMenu.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/Table.h>
#include <tui++/TextMetrics.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/MarkdownViewUI.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

static std::string glyph(Char const &c) {
  return std::string(std::string_view(c));
}

static void settle(std::shared_ptr<Frame> const &frame) {
  frame->validate();
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  // A view that grew its content size revalidates the pane once more.
  frame->validate();
}

// A look-and-feel delegate that keeps the view pinned on every state change,
// ignoring the upward move the default policy reads as the user taking over.
class AlwaysFollowMarkdownViewUI: public laf::MarkdownViewUI {
protected:
  void state_changed(ChangeEvent &e) override {
    if (this->view and this->view->is_auto_scroll()) {
      this->follow_tail();
    } else {
      MarkdownViewUI::state_changed(e);
    }
  }
};

namespace tui {

// A MarkdownView whose delegate the test can swap without a public set_ui():
// create_ui() is the look-and-feel factory point the live switch uses too.
class TestMarkdownView: public MarkdownView {
public:
  bool custom_ui = false;

  void reinstall_ui() {
    update_ui();
  }

protected:
  std::shared_ptr<laf::ComponentUI> create_ui() override {
    if (this->custom_ui) {
      return std::make_shared<AlwaysFollowMarkdownViewUI>();
    }
    return MarkdownView::create_ui();
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);
};

}

void test_MarkdownView() {
  std::fprintf(stderr, "test_MarkdownView: layout, tables, links, images\n");
  terminal.set_type("text");

  auto theme = laf::LookAndFeel::get_current_theme();
  CHECK(theme->get<std::optional<Color>>("MarkdownView.BackgroundColor").has_value());
  CHECK(theme->get<std::optional<Color>>("MarkdownView.ForegroundColor").has_value());
  CHECK((theme->get<Color>("MarkdownView.LinkForegroundColor", Color { 1, 2, 3 }) != Color { 1, 2, 3 }));
  CHECK(theme->get<int>("MarkdownView.Image.MaxHeight", 0) == 20);
  CHECK(theme->get<std::string>("MarkdownView.QuoteBar.Stroke", "") == "HEAVY");
  CHECK(theme->get_border("MarkdownView.QuoteBar") != nullptr);
  CHECK(theme->get_border("MarkdownView.Image.Border") != nullptr);
  CHECK(theme->get<int>("MarkdownView.ContentWidth", -1) == 0);
  CHECK(theme->get<std::string>("MarkdownView.ContentAlignment", "") == "LEFT");
  CHECK(theme->get<int>("MarkdownView.BlockSpacing", -1) == 1);
  CHECK(theme->get<int>("MarkdownView.Heading1.MarginBefore", -1) == 0);
  CHECK((theme->get<Insets>("MarkdownView.QuotePadding") == Insets { }));
  CHECK(theme->get<std::optional<Color>>("MarkdownView.SelectionBackgroundColor").has_value());
  CHECK(theme->get<std::optional<Color>>("MarkdownView.SelectionForegroundColor").has_value());
  CHECK(theme->get<std::optional<Color>>("MarkdownView.Syntax.Keyword.ForegroundColor").has_value());
  CHECK(theme->get<std::optional<Color>>("MarkdownView.Syntax.String.ForegroundColor").has_value());
  CHECK(theme->get<std::optional<Font>>("MarkdownView.Syntax.Comment.Font").has_value());

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto view = make_component<TestMarkdownView>();
  pane->set_viewport_view(view);
  frame->set_visible(true);

  auto paint = [&] {
    capture.str("");
    dynamic_cast<TextScreen &>(screen).clear();
    screen.refresh();
    return capture.str();
  };

  // ---- heading styles ----
  auto heading1 = view->get_heading_style(1);
  CHECK(heading1.font.get_style() == Font::BOLD);
  CHECK(heading1.underline == MarkdownView::HeadingUnderline::DOUBLE);
  CHECK(heading1.caps);
  CHECK(heading1.foreground_color.has_value());
  auto heading4 = view->get_heading_style(4);
  CHECK(heading4.underline == MarkdownView::HeadingUnderline::NONE);
  CHECK(not heading4.caps);
  auto heading6 = view->get_heading_style(6);
  CHECK(heading6.font.get_style() == Font::ITALIC);

  // A theme file may restyle one level without touching the others.
  theme->load_text(R"(
MarkdownView {
    Heading2 {
        Font {
            Style: ITALIC
        }
        ForegroundColor: #123456
        Underline: DOUBLE
        Caps: true
    }
}
)");
  auto heading2 = view->get_heading_style(2);
  CHECK(heading2.font.get_style() == Font::ITALIC);
  CHECK(heading2.underline == MarkdownView::HeadingUnderline::DOUBLE);
  CHECK(heading2.caps);
  CHECK((heading2.foreground_color == Color { 0x12, 0x34, 0x56 }));
  laf::LookAndFeel::get_current()->load_theme({ });

  // ---- the Scrollable contract ----
  CHECK(view->get_scrollable_tracks_viewport_width());
  CHECK(view->get_scrollable_tracks_viewport_width(10));
  CHECK(not view->get_scrollable_tracks_viewport_height());
  CHECK(view->get_scrollable_unit_increment({ }, Orientation::VERTICAL) >= 1);
  CHECK(view->get_scrollable_block_increment(Rectangle { 0, 0, 10, 10 }, Orientation::VERTICAL) >= 1);

  // ---- the preferred size follows the content ----
  view->set_markdown("one line");
  settle(frame);
  auto short_height = view->get_preferred_size().height;
  CHECK(short_height >= 1);

  auto long_markdown = std::string { };
  for (auto i = 0; i < 20; ++i) {
    long_markdown += "paragraph " + std::to_string(i) + "\n\n";
  }
  view->set_markdown(long_markdown);
  settle(frame);
  CHECK(view->get_preferred_size().height > short_height);
  // The pane must see the grown content at startup: the vertical bar is shown
  // and the wheel has a range, without waiting for a key press to re-layout.
  CHECK(pane->vertical_bar_needed());
  CHECK(pane->get_viewport()->get_view_size().height > pane->get_viewport()->get_extent_size().height);

  // ---- every block kind paints ----
  view->set_markdown(
      "# Heading one\n\n"
      "A paragraph with **bold** and `code` and [link](https://example.com).\n\n"
      "- item one\n"
      "- [x] task done\n\n"
      "> quoted line\n\n"
      "```txt\nverbatim line\n```\n\n"
      "---\n");
  settle(frame);
  auto blocks = paint();
  // The top heading is drawn in capitals (its level's style), and no `#`
  // marker reaches the screen.
  for (auto text : { "HEADING ONE", "paragraph with", "bold", "code", "link", "item one", "task done", "quoted line", "verbatim line" }) {
    CHECK(blocks.find(text) != std::string::npos);
  }
  CHECK(blocks.find("#") == std::string::npos);
  CHECK(blocks.find(glyph(Symbols::HORIZONTAL_LIGHT)) != std::string::npos);
  CHECK(blocks.find(glyph(Symbols::CHECK_BOX_CHECKED)) != std::string::npos);

  // ---- a narrow width wraps a paragraph ----
  frame->set_size(Dimension { 12, 20 });
  settle(frame);
  view->set_markdown("alpha beta gamma delta epsilon zeta");
  settle(frame);
  CHECK(view->get_preferred_size().height >= 3);
  auto wrapped = paint();
  CHECK(wrapped.find("alpha") != std::string::npos);
  CHECK(wrapped.find("gamma") != std::string::npos);
  CHECK(wrapped.find("alpha") < wrapped.find("gamma"));

  // ---- a GFM table becomes a real, wrapping Table child ----
  frame->set_size(screen.get_size());
  settle(frame);
  frame->set_size(Dimension { 24, 20 });
  settle(frame);
  view->set_markdown(
      "| K | Note |\n"
      "| --- | --- |\n"
      "| a | one two three four five six |\n");
  settle(frame);
  CHECK(view->get_component_count() == 1);
  auto table = std::dynamic_pointer_cast<Table>(view->get_component(0));
  CHECK(table);
  CHECK(not table->is_sortable());
  CHECK(not table->is_column_reorder_enabled());
  CHECK(table->get_preferred_size().width <= view->get_width());
  CHECK(view->get_preferred_size().height >= 3 * view->get_scrollable_unit_increment({ }, Orientation::VERTICAL));
  auto table_stream = paint();
  for (auto text : { "K", "Note", "a", "one", "five", "six" }) {
    CHECK(table_stream.find(text) != std::string::npos);
  }

  // ---- OSC 8 is opt-in: the default paints links without a target ----
  frame->set_size(screen.get_size());
  settle(frame);
  view->set_markdown("[link](https://example.com)");
  settle(frame);
  auto link_stream = paint();
  CHECK(link_stream.find("\x1b]8;;https://example.com\x1b\\") == std::string::npos);
  view->set_osc8_links(true);
  settle(frame);
  link_stream = paint();
  CHECK(link_stream.find("\x1b]8;;https://example.com\x1b\\") != std::string::npos);
  CHECK(link_stream.find("\x1b]8;;\x1b\\") != std::string::npos);

  // ---- an image degrades to its alt placeholder on the text backend ----
  view->set_markdown("![Alt text](missing.png)");
  settle(frame);
  auto image_stream = paint();
  CHECK(image_stream.find("Alt text") != std::string::npos);
  // The placeholder carries the theme's line border around the alt text.
  CHECK(image_stream.find(std::string { std::string_view(Symbols::HORIZONTAL_LIGHT) }) != std::string::npos);

  // ---- basic HTML headings and links ----
  view->set_markdown("<h2>Html Head</h2>\n\n<a href=\"https://html.example/x\">html link</a>");
  settle(frame);
  auto html_stream = paint();
  CHECK(html_stream.find("HTML HEAD") != std::string::npos);
  CHECK(html_stream.find("html link") != std::string::npos);
  CHECK(html_stream.find("\x1b]8;;https://html.example/x\x1b\\") != std::string::npos);

  // ---- a Ctrl+click inside a link rectangle calls the handler ----
  view->set_markdown("[go](https://click.example)");
  settle(frame);
  auto activated = std::string { };
  view->set_link_handler([&](std::string_view url) {
    activated = std::string(url);
    return true;
  });
  auto click = MouseClickEvent { view, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON) | InputEvent::CTRL_DOWN, 0, 0, 1, false };
  view->dispatch_event(click);
  CHECK(activated.empty()); // a plain click is the selection gesture
  auto ctrl_press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON) | InputEvent::CTRL_DOWN, 0, 0, false };
  view->dispatch_event(ctrl_press);
  CHECK(activated == "https://click.example");

  // ---- a plain press keeps selecting instead of activating ----
  activated.clear();
  auto plain_press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, false };
  view->dispatch_event(plain_press);
  CHECK(activated.empty());
  auto plain_click = MouseClickEvent { view, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, 1, false };
  view->dispatch_event(plain_click);
  CHECK(activated.empty());

  // ---- hovering a link shows the hand, leaving it restores the pointer ----
  capture.str("");
  auto hover = MouseMoveEvent { view, InputEvent::NO_MODIFIERS, 0, 0 };
  view->dispatch_event(hover);
  CHECK(capture.str().find("\x1b]22;pointer\x1b\\") != std::string::npos);
  capture.str("");
  auto leave = MouseMoveEvent { view, InputEvent::NO_MODIFIERS, 5000, 5000 };
  view->dispatch_event(leave);
  CHECK(capture.str().find("\x1b]22;\x1b\\") != std::string::npos);

  // The hovered link paints inverted, so the hover is visible on terminals
  // that ignore OSC 22 too.
  auto inverted = [](std::string const &stream) {
    return stream.find("\x1b[7m") != std::string::npos or stream.find("\x1b[4;7m") != std::string::npos;
  };
  capture.str("");
  view->dispatch_event(hover);
  CHECK(inverted(paint()));
  view->dispatch_event(leave);
  CHECK(not inverted(paint()));

  // A javascript: target is not handed to the program.
  activated.clear();
  view->set_markdown("[x](javascript:alert(1))");
  settle(frame);
  auto javascript_stream = paint();
  CHECK(javascript_stream.find("\x1b]8;;javascript:alert(1)\x1b\\") != std::string::npos);
  auto javascript_press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON) | InputEvent::CTRL_DOWN, 0, 0, false };
  view->dispatch_event(javascript_press);
  CHECK(activated.empty());
  view->set_link_handler({ });

  // ---- a link in a table cell is hit-tested and hoverable ----
  view->set_markdown("| H |\n| --- |\n| [cell](https://cell.example) |");
  settle(frame);
  auto cell_table = std::dynamic_pointer_cast<Table>(view->get_component(0));
  CHECK(cell_table);
  auto metrics = screen.get_text_metrics();
  auto step = metrics->get_line_height();
  auto cell_bounds = cell_table->get_cell_bounds(0, 0);
  auto link_x = cell_bounds.x + cell_table->get_cell_text_x(0, 0) + std::max(1, metrics->get_char_width('M') / 2);
  auto link_y = cell_bounds.y + step / 2;
  view->set_link_handler([&](std::string_view url) {
    activated = std::string(url);
    return true;
  });

  capture.str("");
  auto table_hover = MouseMoveEvent { cell_table, InputEvent::NO_MODIFIERS, link_x, link_y };
  cell_table->dispatch_event(table_hover);
  CHECK(capture.str().find("\x1b]22;pointer\x1b\\") != std::string::npos);

  // Only the Ctrl+press activates the cell link; a plain click leaves the
  // table's selection and edit gestures alone.
  auto table_click = MouseClickEvent { cell_table, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), link_x, link_y, 1, false };
  cell_table->dispatch_event(table_click);
  CHECK(activated.empty());
  CHECK(not cell_table->is_editing());

  auto table_press = MousePressEvent { cell_table, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON) | InputEvent::CTRL_DOWN, link_x, link_y, false };
  cell_table->dispatch_event(table_press);
  CHECK(activated == "https://cell.example");
  CHECK(not cell_table->is_editing());

  // ---- CLICK mode activates on a plain press+click, not on a drag ----
  view->set_markdown("[go](https://plain.example)");
  settle(frame);
  CHECK(view->get_link_activation() == MarkdownView::LinkActivation::CTRL_CLICK);
  activated.clear();
  view->set_link_handler([&](std::string_view url) {
    activated = std::string(url);
    return true;
  });
  view->set_link_activation(MarkdownView::LinkActivation::CLICK);
  CHECK(view->get_link_activation() == MarkdownView::LinkActivation::CLICK);
  auto click_press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, false };
  view->dispatch_event(click_press);
  CHECK(activated.empty());
  auto click_release = MousePressEvent { view, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, false };
  view->dispatch_event(click_release);
  auto click_mode_click = MouseClickEvent { view, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, 1, false };
  view->dispatch_event(click_mode_click);
  CHECK(activated == "https://plain.example");

  // A drag that starts on the link suppresses the click activation.
  activated.clear();
  view->dispatch_event(click_press);
  auto link_drag = MouseDragEvent { view, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, 5, 0 };
  view->dispatch_event(link_drag);
  view->dispatch_event(click_release);
  auto dragged_click = MouseClickEvent { view, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, 1, false };
  view->dispatch_event(dragged_click);
  CHECK(activated.empty());

  // A handler returning false leaves the plain selection click in place.
  view->set_link_handler([&](std::string_view) { return false; });
  view->dispatch_event(click_press);
  view->dispatch_event(click_release);
  view->dispatch_event(click_mode_click);
  CHECK(activated.empty());
  view->set_link_activation(MarkdownView::LinkActivation::CTRL_CLICK);
  view->set_link_handler({ });

  // In CLICK mode a table cell link fires on a plain press+click and still
  // rejects the cell edit gesture.
  view->set_markdown("| H |\n| --- |\n| [cell](https://cell.example) |");
  settle(frame);
  auto click_table = std::dynamic_pointer_cast<Table>(view->get_component(0));
  CHECK(click_table);
  view->set_link_handler([&](std::string_view url) {
    activated = std::string(url);
    return true;
  });
  view->set_link_activation(MarkdownView::LinkActivation::CLICK);
  activated.clear();
  auto cell_plain_press = MousePressEvent { click_table, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), link_x, link_y, false };
  click_table->dispatch_event(cell_plain_press);
  auto cell_plain_click = MouseClickEvent { click_table, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), link_x, link_y, 1, false };
  click_table->dispatch_event(cell_plain_click);
  CHECK(activated == "https://cell.example");
  CHECK(not click_table->is_editing());
  view->set_link_activation(MarkdownView::LinkActivation::CTRL_CLICK);
  view->set_link_handler({ });

  // ---- a #fragment link scrolls to the matching heading's anchor ----
  {
    frame->set_size(Dimension { 40, 10 });
    settle(frame);
    auto anchor_doc = std::string {
      "[jump](#hello-world-1)\n\n"
      "# Hello, world!\n\n"
    };
    for (auto i = 0; i != 20; ++i) {
      anchor_doc += "filler " + std::to_string(i) + "\n\n";
    }
    anchor_doc += "# Hello, world!\n\ntarget body\n";
    for (auto i = 0; i != 15; ++i) {
      anchor_doc += "trailing " + std::to_string(i) + "\n\n";
    }
    view->set_markdown(anchor_doc);
    pane->get_viewport()->set_view_position(0, 0);
    settle(frame);
    auto anchor_outline = view->build_outline();
    CHECK(anchor_outline.children.size() == 3);
    auto *target_heading = anchor_outline.children.back().block;
    CHECK(target_heading and target_heading->kind == markdown::Block::Kind::HEADING);

    activated.clear();
    view->set_link_handler([&](std::string_view url) {
      activated = std::string(url);
      return true;
    });
    auto press_fragment = [&] {
      auto press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON) | InputEvent::CTRL_DOWN, 0, 0, false };
      view->dispatch_event(press);
    };
    press_fragment();
    settle(frame);
    CHECK(activated.empty()); // a matched fragment does not reach the handler
    auto const anchor_y = pane->get_viewport()->get_view_position().y;
    CHECK(anchor_y > 0);
    CHECK(view->get_block_at(anchor_y) == target_heading);

    // A missing anchor still falls back to the program handler.
    view->set_markdown("[lost](#no-such-heading)\n\n# Present\n");
    pane->get_viewport()->set_view_position(0, 0);
    settle(frame);
    activated.clear();
    press_fragment();
    CHECK(activated == "#no-such-heading");

    // A heading inside a collapsed details block expands when its anchor is followed.
    view->set_markdown("[inside](#inside-details)\n\n<details><summary>Fold</summary>\n\n# Inside Details\n\nhidden body\n</details>\n");
    pane->get_viewport()->set_view_position(0, 0);
    settle(frame);
    auto details_outline = view->build_outline();
    auto *anchor_details = details_outline.children.back().block;
    CHECK(anchor_details and anchor_details->kind == markdown::Block::Kind::DETAILS);
    CHECK(view->is_collapsed(*anchor_details));
    press_fragment();
    settle(frame);
    CHECK(activated == "#no-such-heading"); // still only the earlier miss
    CHECK(not view->is_collapsed(*anchor_details));
    CHECK(paint().find("INSIDE DETAILS") != std::string::npos);

    // In CLICK mode a plain press+click follows a TOC link without the handler.
    view->set_link_activation(MarkdownView::LinkActivation::CLICK);
    auto toc_doc = std::string {
      "## Contents\n\n"
      "[intro](#target)\n\n"
      "## Target\n\n"
    };
    for (auto i = 0; i != 15; ++i) {
      toc_doc += "trailing " + std::to_string(i) + "\n\n";
    }
    view->set_markdown(toc_doc);
    pane->get_viewport()->set_view_position(0, 0);
    settle(frame);
    auto toc_outline = view->build_outline();
    CHECK(toc_outline.children.size() == 2);
    auto *toc_target = toc_outline.children.back().block;
    CHECK(toc_target and toc_target->kind == markdown::Block::Kind::HEADING);
    activated.clear();
    auto toc_press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 2, false };
    view->dispatch_event(toc_press);
    auto toc_release = MousePressEvent { view, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 2, false };
    view->dispatch_event(toc_release);
    auto toc_click = MouseClickEvent { view, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 2, 1, false };
    view->dispatch_event(toc_click);
    settle(frame);
    CHECK(activated.empty());
    auto const toc_y = pane->get_viewport()->get_view_position().y;
    CHECK(toc_y > 0);
    CHECK(view->get_block_at(toc_y) == toc_target);
    view->set_link_activation(MarkdownView::LinkActivation::CTRL_CLICK);

    // Fragment links are not OSC 8 targets for the terminal; https links are.
    view->set_osc8_links(true);
    view->set_markdown("[go](#present)\n\n# Present\n");
    settle(frame);
    CHECK(paint().find("\x1b]8;;#present\x1b\\") == std::string::npos);
    view->set_markdown("[go](https://example.com)\n\n# Present\n");
    settle(frame);
    CHECK(paint().find("\x1b]8;;https://example.com\x1b\\") != std::string::npos);

    // A fragment link in a table cell navigates the view too.
    auto table_anchor_doc = std::string { "| H |\n| --- |\n| [jump](#far-target) |\n\n" };
    for (auto i = 0; i != 20; ++i) {
      table_anchor_doc += "filler " + std::to_string(i) + "\n\n";
    }
    table_anchor_doc += "## Far Target\n";
    view->set_markdown(table_anchor_doc);
    pane->get_viewport()->set_view_position(0, 0);
    settle(frame);
    auto anchor_table = std::dynamic_pointer_cast<Table>(view->get_component(0));
    CHECK(anchor_table);
    auto anchor_metrics = screen.get_text_metrics();
    auto anchor_step = anchor_metrics->get_line_height();
    auto anchor_cell = anchor_table->get_cell_bounds(0, 0);
    auto anchor_link_x = anchor_cell.x + anchor_table->get_cell_text_x(0, 0) + std::max(1, anchor_metrics->get_char_width('M') / 2);
    auto anchor_link_y = anchor_cell.y + anchor_step / 2;
    activated.clear();
    auto anchor_table_press = MousePressEvent { anchor_table, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON) | InputEvent::CTRL_DOWN, anchor_link_x, anchor_link_y, false };
    anchor_table->dispatch_event(anchor_table_press);
    settle(frame);
    CHECK(activated.empty());
    CHECK(pane->get_viewport()->get_view_position().y > 0);

    view->set_link_handler({ });
    frame->set_size(screen.get_size());
    settle(frame);
  }

  // ---- a streamed document renders as complete lines arrive ----
  view->begin_markdown();
  settle(frame);
  view->append_markdown("| Stream |\n| --- |\n");
  settle(frame);
  CHECK(view->get_component_count() == 1); // the header block is a Table child
  view->append_markdown("first line");
  settle(frame);
  CHECK(paint().find("first line") == std::string::npos); // partial line held
  view->append_markdown("\n");
  settle(frame);
  auto first_paint = paint();
  CHECK(first_paint.find("first line") != std::string::npos);
  CHECK(first_paint.find("second line") == std::string::npos);
  view->append_markdown("second li");
  settle(frame);
  CHECK(paint().find("second li") == std::string::npos);
  view->append_markdown("ne\n");
  settle(frame);
  CHECK(paint().find("second line") != std::string::npos);
  view->append_markdown("tail without newline");
  settle(frame);
  CHECK(paint().find("tail without newline") == std::string::npos);
  view->finish_markdown();
  settle(frame);
  CHECK(paint().find("tail without newline") != std::string::npos);
  CHECK(view->get_markdown() == "| Stream |\n| --- |\nfirst line\nsecond line\ntail without newline");

  // ---- replacing a block keeps earlier blocks' state and drops stale children ----
  view->set_markdown(
      "<details><summary>Fold</summary>\n\nfolded body\n</details>\n\n"
      "| H |\n| --- |\n| cell |\n\n"
      "last paragraph\n");
  settle(frame);
  CHECK(view->get_block_count() == 3);
  auto replace_outline = view->build_outline();
  CHECK(replace_outline.children.size() == 3);
  auto *kept_details = replace_outline.children[0].block;
  CHECK(kept_details and kept_details->kind == markdown::Block::Kind::DETAILS);
  view->set_collapsed(*kept_details, false);
  settle(frame);
  CHECK(view->get_component_count() == 1);
  CHECK(view->replace_markdown_block(1, "replacement **text**\n\nsecond block"));
  settle(frame);
  CHECK(view->get_block_count() == 4);
  CHECK(view->build_outline().children[0].block == kept_details);
  CHECK(not view->is_collapsed(*kept_details));
  CHECK(view->get_component_count() == 0);
  auto replaced_stream = paint();
  CHECK(replaced_stream.find("folded body") != std::string::npos);
  CHECK(replaced_stream.find("replacement") != std::string::npos);
  CHECK(replaced_stream.find("second block") != std::string::npos);
  CHECK(replaced_stream.find("last paragraph") != std::string::npos);
  CHECK(replaced_stream.find("cell") == std::string::npos);
  CHECK(not view->replace_markdown_block(9, "missing"));

  // ---- replacing the streamed tail keeps committed blocks and auto-scroll ----
  view->begin_markdown();
  settle(frame);
  view->append_markdown("intro paragraph\n\nstreamed **part**\n\npartial");
  settle(frame);
  CHECK(view->get_block_count() == 2);
  CHECK(paint().find("intro paragraph") != std::string::npos);
  CHECK(paint().find("streamed") != std::string::npos);
  view->replace_markdown_tail("updated tail\n\nsecond tail block");
  settle(frame);
  CHECK(view->is_auto_scroll());
  CHECK(view->get_block_count() == 3);
  CHECK(view->get_markdown() == "intro paragraph\n\nupdated tail\n\nsecond tail block");
  CHECK(paint().find("intro paragraph") != std::string::npos);
  CHECK(paint().find("updated tail") != std::string::npos);
  CHECK(paint().find("second tail block") != std::string::npos);
  CHECK(paint().find("streamed") == std::string::npos);
  CHECK(paint().find("partial") == std::string::npos);
  view->append_markdown("\n\nappended after replacement\n");
  settle(frame);
  CHECK(paint().find("appended after replacement") != std::string::npos);

  // ---- a streamed document follows its end until the user takes over ----
  frame->set_size(Dimension { 40, 10 });
  settle(frame);
  auto follow_viewport = pane->get_viewport();
  auto follow_text = std::string { };
  for (auto i = 0; i != 40; ++i) {
    follow_text += "line " + std::to_string(i) + "\n\n";
  }
  view->begin_markdown();
  settle(frame);
  view->append_markdown(follow_text);
  settle(frame);
  auto follow_bottom = [&] {
    return std::max(0, follow_viewport->get_view_size().height - follow_viewport->get_height());
  };
  CHECK(follow_viewport->get_view_position().y == follow_bottom());

  // A wheel-up moves the viewport; the autoscroll policy sees the move and
  // stops. Later appends keep the position.
  follow_viewport->dispatch_event<MouseWheelEvent>(InputEvent::NO_MODIFIERS, 0, 0, -1);
  settle(frame);
  CHECK(follow_viewport->get_view_position().y < follow_bottom());
  view->append_markdown("while the user reads the top\n\n");
  settle(frame);
  CHECK(follow_viewport->get_view_position().y < follow_bottom());

  // A programmatic move up stops the follow the same way.
  follow_viewport->set_view_position(0, 0);
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == 0);
  view->append_markdown("and keeps reading\n\n");
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == 0);

  // Scrolling back to the end resumes the follow.
  follow_viewport->set_view_position(0, follow_viewport->get_view_size().height);
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == follow_bottom());
  view->append_markdown("the tail again\n\n");
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == follow_bottom());

  // The look-and-feel delegate owns the policy: one that pins on every state
  // change keeps following through the same upward move.
  view->custom_ui = true;
  view->reinstall_ui();
  settle(frame);
  follow_viewport->set_view_position(0, 0);
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == follow_bottom());
  view->append_markdown("pinned by the delegate\n\n");
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == follow_bottom());

  // The default delegate stops on the same move.
  view->custom_ui = false;
  view->reinstall_ui();
  settle(frame);
  follow_viewport->set_view_position(0, 0);
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == 0);

  // Leave the next section at the top: the user scrolls away.
  follow_viewport->set_view_position(0, 0);
  settle(frame);

  // ---- following the end is an explicit opt-in ----
  auto static_text = std::string { };
  for (auto i = 0; i != 40; ++i) {
    static_text += "static " + std::to_string(i) + "\n\n";
  }
  view->set_markdown(static_text);
  settle(frame);
  CHECK(not view->is_auto_scroll());
  CHECK(follow_viewport->get_view_position().y == 0);
  view->set_auto_scroll(true);
  settle(frame);
  CHECK(view->is_auto_scroll());
  CHECK(follow_viewport->get_view_position().y == follow_bottom());
  view->set_auto_scroll(false);
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == follow_bottom()); // no jump back
  follow_viewport->set_view_position(0, 0);
  settle(frame);
  CHECK(follow_viewport->get_view_position().y == 0);

  // ---- a large document materializes only the render window ----
  auto large = std::string { };
  large += "| Top |\n| --- |\n| top cell |\n\n";
  for (auto i = 0; i != 200; ++i) {
    large += "paragraph " + std::to_string(i) + "\n\n";
  }
  large += "| Bottom |\n| --- |\n| bottom cell |\n";

  frame->set_size(Dimension { 40, 10 });
  settle(frame);
  view->set_markdown(large);
  settle(frame);
  CHECK(not view->is_auto_scroll());
  CHECK(pane->get_viewport()->get_view_position().y == 0);
  CHECK(view->get_component_count() == 1);
  auto top_weak = std::weak_ptr<Component>(view->get_component(0));
  auto top_window = paint();
  CHECK(top_window.find("top cell") != std::string::npos);
  CHECK(top_window.find("paragraph 0") != std::string::npos);
  CHECK(top_window.find("paragraph 199") == std::string::npos);
  CHECK(top_window.find("bottom cell") == std::string::npos);

  // A scroll inside the materialized window reuses the same table child.
  auto viewport = pane->get_viewport();
  viewport->set_view_position(0, 5);
  settle(frame);
  CHECK(view->get_component_count() == 1);
  CHECK(view->get_component(0) == top_weak.lock());

  // The empty file was measured lazily; End scans the rest and jumps to the
  // real end (like Ctrl+End in a text area).
  auto content_height = view->get_preferred_size().height;
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  auto end_key = KeyEvent { frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_END, InputEvent::NO_MODIFIERS };
  frame->dispatch_event(end_key);
  settle(frame);
  CHECK(not view->is_auto_scroll()); // a jump does not opt in to following
  CHECK(view->get_preferred_size().height > content_height);
  CHECK(view->get_component_count() == 1);
  CHECK(top_weak.expired()); // the top table was removed, not just hidden
  auto bottom_weak = std::weak_ptr<Component>(view->get_component(0));
  auto bottom_window = paint();
  CHECK(bottom_window.find("bottom cell") != std::string::npos);
  CHECK(bottom_window.find("paragraph 199") != std::string::npos);
  CHECK(bottom_window.find("top cell") == std::string::npos);
  CHECK(bottom_window.find("paragraph 0") == std::string::npos);

  viewport->set_view_position(0, 0);
  settle(frame);
  CHECK(view->get_component_count() == 1);
  CHECK(bottom_weak.expired()); // and so was the bottom table on the way back
  auto back_window = paint();
  CHECK(back_window.find("top cell") != std::string::npos);
  CHECK(back_window.find("bottom cell") == std::string::npos);

  // ---- leaving the viewport materializes the whole document ----
  auto current_top_weak = std::weak_ptr<Component>(view->get_component(0));
  frame->add(view); // reparents out of the Viewport
  settle(frame);
  CHECK(view->get_component_count() == 2); // the bottom table came back too

  pane->set_viewport_view(view);
  frame->add(pane); // the frame's layout slot went with the reparented view
  settle(frame);
  CHECK(view->get_component_count() == 1); // windowed at the top again
  CHECK(current_top_weak.lock() == view->get_component(0));

  // ---- growing the viewport height alone re-renders the window ----
  // The table below the small window is not materialized until the taller
  // viewport brings it into the window; the width, and so the measure, does
  // not change.
  auto tall = std::string { };
  for (auto i = 0; i != 40; ++i) {
    tall += "paragraph " + std::to_string(i) + "\n\n";
  }
  tall += "| Tall |\n| --- |\n| tall cell |\n";
  view->set_markdown(tall);
  settle(frame);
  CHECK(view->get_component_count() == 0);
  auto measured = view->get_preferred_size();

  frame->set_size(Dimension { 40, 40 });
  settle(frame);
  CHECK(view->get_preferred_size().width == measured.width);
  CHECK(view->get_preferred_size().height > measured.height); // measured further
  CHECK(view->get_component_count() == 1);

  // ---- a live look-and-feel re-measure keeps the document ----
  frame->set_size(screen.get_size());
  settle(frame);
  view->set_markdown("# Live\n\ntext");
  settle(frame);
  auto before_switch = view->get_preferred_size();
  view->reinstall_ui();
  settle(frame);
  auto after_switch = view->get_preferred_size();
  CHECK(after_switch.height == before_switch.height);
  CHECK(after_switch.height > 0);
  auto live_stream = paint();
  CHECK(live_stream.find("LIVE") != std::string::npos);

  // ---- a code block's tab expands and never reaches the terminal ----
  // A tab sent as itself moves the terminal's cursor to a tab stop: the rest
  // of the row's run -- the scroll bar and the frame border included -- lands
  // in the wrong cells, while the emitter's shadow records the right ones.
  view->set_markdown("```\na\tb\n```");
  settle(frame);
  auto tab_stream = paint();
  CHECK(tab_stream.find('\t') == std::string::npos);
  CHECK(tab_stream.find("a    b") != std::string::npos);

  // ---- a fenced code block is highlighted per token ----
  theme = laf::LookAndFeel::get_current_theme();
  // The colour parameters, not a whole sequence: a token with a font style is
  // emitted with the attributes in the same SGR.
  auto rgb = [](Color const &color) {
    return "38;2;" + std::to_string(color.red()) + ";" + std::to_string(color.green()) + ";" + std::to_string(color.blue());
  };
  auto keyword_color = theme->get<Color>("MarkdownView.Syntax.Keyword.ForegroundColor", Color { 1, 2, 3 });
  auto type_color = theme->get<Color>("MarkdownView.Syntax.Type.ForegroundColor", Color { 4, 5, 6 });
  auto string_color = theme->get<Color>("MarkdownView.Syntax.String.ForegroundColor", Color { 7, 8, 9 });
  CHECK((keyword_color != Color { 1, 2, 3 }));
  CHECK((type_color != Color { 4, 5, 6 }));
  CHECK((string_color != Color { 7, 8, 9 }));

  view->set_markdown("```cpp\nint value = 42; // note\nreturn \"text\";\n```");
  settle(frame);
  auto code_stream = paint();
  CHECK(code_stream.find("value") != std::string::npos);
  CHECK(code_stream.find(rgb(type_color)) != std::string::npos);
  CHECK(code_stream.find(rgb(keyword_color)) != std::string::npos);
  CHECK(code_stream.find(rgb(string_color)) != std::string::npos);

  // An unknown fence stays plain: no token colour reaches the terminal.
  view->set_markdown("```unknown\nint value = 42;\n```");
  settle(frame);
  auto unknown_stream = paint();
  CHECK(unknown_stream.find("value") != std::string::npos);
  CHECK(unknown_stream.find(rgb(type_color)) == std::string::npos);
  CHECK(unknown_stream.find(rgb(keyword_color)) == std::string::npos);

  // Copying a highlighted block returns its text once, not per token span.
  view->set_markdown("```cpp\nint x = 1;\n```");
  settle(frame);
  view->select_all();
  Clipboard::set_text("");
  view->copy();
  auto copied = Clipboard::get_text();
  CHECK(copied.find("int x = 1;") != std::string::npos);
  CHECK(copied.find("int x = 1;") == copied.rfind("int x = 1;"));

  // ---- quote bubbles, role classes, callouts and selection ----
  frame->set_size(screen.get_size());
  settle(frame);
  theme = laf::LookAndFeel::get_current_theme();
  theme->load_text(R"(
MarkdownView {
    QuoteBackgroundColor: #112233
    QuoteForegroundColor: #445566
    QuotePadding {
        Top: 0
        Left: 1
        Bottom: 0
        Right: 1
    }
    SelectionBackgroundColor: #010203
    SelectionForegroundColor: #040506
    Class {
        owner {
            ForegroundColor: #778899
            BackgroundColor: #aabbcc
            Border: LineBorder {
                Stroke: LIGHT
                Color: #010203
                Rounded: true
            }
            Alignment: RIGHT
        }
    }
    Callout {
        WARNING {
            BarColor: #ddeeff
            TitleForegroundColor: #ffeedd
        }
    }
}
)");

  // A quoted line gets the bubbled background, its own foreground and the
  // shrink-to-fit geometry (the line's text still starts at the content edge).
  view->set_markdown("> hello");
  settle(frame);
  auto quote_stream = paint();
  CHECK(quote_stream.find("hello") != std::string::npos);
  CHECK(quote_stream.find("\x1b[48;2;17;34;51m") != std::string::npos);
  CHECK(quote_stream.find("\x1b[38;2;68;85;102m") != std::string::npos);

  // A span class colours the role label and its background.
  view->set_markdown("[you:]{.owner} hi");
  settle(frame);
  auto class_stream = paint();
  CHECK(class_stream.find("you:") != std::string::npos);
  CHECK(class_stream.find("\x1b[38;2;119;136;153m") != std::string::npos);
  CHECK(class_stream.find("\x1b[48;2;170;187;204m") != std::string::npos);

  // A fenced role block carries the class through its children and draws no
  // fence markers.
  view->set_markdown("::: owner\nright **turn**\n:::");
  settle(frame);
  auto role_stream = paint();
  CHECK(role_stream.find("right") != std::string::npos);
  CHECK(role_stream.find("turn") != std::string::npos);
  CHECK(role_stream.find(":::") == std::string::npos);
  CHECK(role_stream.find("\x1b[38;2;119;136;153m") != std::string::npos);
  // The role bubble is framed with the class's rounded border.
  CHECK(role_stream.find(glyph(Symbols::DOWN_AND_RIGHT_ARC)) != std::string::npos);
  CHECK(role_stream.find(glyph(Symbols::UP_AND_LEFT_ARC)) != std::string::npos);
  CHECK(role_stream.find("\x1b[38;2;1;2;3m") != std::string::npos);

  // A callout draws its kind as a bold title and consumes the marker.
  view->set_markdown("> [!WARNING]\n> danger");
  settle(frame);
  auto callout_stream = paint();
  CHECK(callout_stream.find("WARNING") != std::string::npos);
  CHECK(callout_stream.find("danger") != std::string::npos);
  CHECK(callout_stream.find("[!WARNING]") == std::string::npos);
  CHECK(callout_stream.find("\x1b[38;2;255;238;221m") != std::string::npos);

  // ---- a details block collapses to its summary row and toggles on click ----
  view->set_markdown(
      "<details>\n"
      "<summary>Hidden body</summary>\n\n"
      "secret paragraph\n\n"
      "</details>\n\n"
      "after details\n");
  settle(frame);
  auto collapsed_height = view->get_preferred_size().height;
  auto collapsed_stream = paint();
  CHECK(collapsed_stream.find("Hidden body") != std::string::npos);
  CHECK(collapsed_stream.find("secret paragraph") == std::string::npos);
  CHECK(collapsed_stream.find("after details") != std::string::npos);
  CHECK(collapsed_stream.find(glyph(Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK)) != std::string::npos);
  auto details_at_top = view->get_block_at(0);
  CHECK(details_at_top and (*details_at_top)->kind == markdown::Block::Kind::DETAILS);
  CHECK(view->is_collapsed(**details_at_top));
  auto press_header = [&] {
    auto press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, false };
    view->dispatch_event(press);
  };
  press_header();
  settle(frame);
  auto expanded_height = view->get_preferred_size().height;
  CHECK(expanded_height > collapsed_height);
  CHECK(not view->is_collapsed(**details_at_top));
  auto expanded_stream = paint();
  CHECK(expanded_stream.find("secret paragraph") != std::string::npos);
  CHECK(expanded_stream.find(glyph(Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK)) != std::string::npos);
  press_header();
  settle(frame);
  CHECK(view->is_collapsed(**details_at_top));
  CHECK(view->get_preferred_size().height == collapsed_height);
  CHECK(view->get_block_at(0) == details_at_top);

  // `<details open>` starts expanded; a class uses the role bubble.
  view->set_markdown("<details open><summary>Shown</summary>\n\nvisible body\n</details>");
  settle(frame);
  auto open_at_top = view->get_block_at(0);
  CHECK(open_at_top and (*open_at_top)->kind == markdown::Block::Kind::DETAILS);
  CHECK(not view->is_collapsed(**open_at_top));
  CHECK(paint().find("visible body") != std::string::npos);

  view->set_markdown("<details open class=\"owner\"><summary>Classed</summary>\n\ninside classed\n</details>");
  settle(frame);
  auto classed_stream = paint();
  CHECK(classed_stream.find("Classed") != std::string::npos);
  CHECK(classed_stream.find("inside classed") != std::string::npos);
  CHECK(classed_stream.find("\x1b[38;2;119;136;153m") != std::string::npos);
  CHECK(classed_stream.find(glyph(Symbols::DOWN_AND_RIGHT_ARC)) != std::string::npos);
  auto classed_at_top = view->get_block_at(0);
  CHECK(classed_at_top and (*classed_at_top)->kind == markdown::Block::Kind::DETAILS);
  auto *classed_details = *classed_at_top;
  auto border_width = [&] {
    auto stream = paint();
    auto edge = glyph(Symbols::HORIZONTAL_LIGHT);
    auto count = std::size_t { 0 };
    for (auto at = stream.find(edge); at != std::string::npos; at = stream.find(edge, at + edge.size())) {
      ++count;
    }
    return count;
  };
  auto const expanded_border = border_width();
  view->set_collapsed(*classed_details, true);
  settle(frame);
  auto const collapsed_border = border_width();
  CHECK(collapsed_border < expanded_border);
  view->set_collapsed(*classed_details, false);
  settle(frame);
  CHECK(border_width() == expanded_border);

  // A collapsed child is not copied and scrolling to it expands its ancestor.
  view->set_markdown("<details><summary>Only header</summary>\n\nhidden text\n</details>");
  settle(frame);
  view->select_all();
  Clipboard::set_text("");
  view->copy();
  auto copied_details = Clipboard::get_text();
  CHECK(copied_details.find("Only header") != std::string::npos);
  CHECK(copied_details.find("hidden text") == std::string::npos);
  view->clear_selection();

  view->set_markdown("<details><summary>Fold</summary>\n\nchild paragraph\n</details>\n");
  settle(frame);
  auto fold_outline = view->build_outline();
  CHECK(fold_outline.children.size() == 1);
  CHECK(fold_outline.children[0].kind == markdown::OutlineKind::DETAILS);
  auto *fold_block = fold_outline.children[0].block;
  auto *child_block = fold_outline.children[0].children[0].block;
  CHECK(fold_block and child_block);
  CHECK(view->is_collapsed(*fold_block));
  view->scroll_to_block(child_block);
  settle(frame);
  CHECK(not view->is_collapsed(*fold_block));
  CHECK(paint().find("child paragraph") != std::string::npos);

  // A stable streamed details block keeps its user state across appends.
  view->begin_markdown();
  settle(frame);
  view->append_markdown("<details><summary>Streamed</summary>\n\nstream body\n</details>\n\ntail paragraph\n\n");
  settle(frame);
  auto stream_outline = view->build_outline();
  CHECK(stream_outline.children.size() >= 1);
  auto *stream_details = stream_outline.children[0].block;
  CHECK(stream_details and stream_details->kind == markdown::Block::Kind::DETAILS);
  CHECK(view->is_collapsed(*stream_details));
  view->set_collapsed(*stream_details, false);
  settle(frame);
  CHECK(not view->is_collapsed(*stream_details));
  view->append_markdown("more text\n\n");
  settle(frame);
  auto after_stream_outline = view->build_outline();
  CHECK(after_stream_outline.children[0].block == stream_details);
  CHECK(not view->is_collapsed(*stream_details));
  CHECK(paint().find("stream body") != std::string::npos);

  // ---- opening a collapsed details can defer its body behind a busy row ----
  frame->set_size(Dimension { 40, 8 });
  settle(frame);
  view->set_markdown("<details><summary>Lazy</summary></details>\n\nafter lazy\n");
  settle(frame);
  auto lazy_at_top = view->get_block_at(0);
  CHECK(lazy_at_top and (*lazy_at_top)->kind == markdown::Block::Kind::DETAILS);
  auto *lazy_details = *lazy_at_top;
  auto const lazy_collapsed_height = view->get_preferred_size().height;
  auto lazy_opens = 0;
  auto lazy_complete = std::function<void(std::string_view)> { };
  auto lazy_listener = [&](DetailsOpenEvent &e) {
    if (e.block == lazy_details and e.block->children.empty()) {
      ++lazy_opens;
      lazy_complete = e.defer();
    }
  };
  view->add_listener(lazy_listener);
  auto press_summary = [&] {
    auto press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, false };
    view->dispatch_event(press);
    settle(frame);
  };
  press_summary();
  CHECK(lazy_opens == 1);
  CHECK(lazy_complete);
  CHECK(not view->is_collapsed(*lazy_details));
  auto const lazy_step = view->get_scrollable_unit_increment({ }, Orientation::VERTICAL);
  CHECK(view->get_preferred_size().height >= lazy_collapsed_height + lazy_step);
  CHECK(view->get_component_count() == 1);
  auto busy = std::dynamic_pointer_cast<BusyIndicator>(view->get_component(0));
  CHECK(busy and busy->is_running());
  CHECK(busy->get_height() == lazy_step);

  // Collapsing hides the busy row; reopening shows it again without asking
  // the listener for the content a second time.
  press_summary();
  CHECK(view->is_collapsed(*lazy_details));
  CHECK(view->get_component_count() == 0);
  press_summary();
  CHECK(not view->is_collapsed(*lazy_details));
  CHECK(lazy_opens == 1);
  CHECK(view->get_component_count() == 1);

  lazy_complete("loaded **body**");
  settle(frame);
  CHECK(not view->is_collapsed(*lazy_details));
  CHECK(view->get_component_count() == 0);
  auto lazy_stream = paint();
  CHECK(lazy_stream.find("loaded") != std::string::npos);
  CHECK(lazy_stream.find("body") != std::string::npos);
  CHECK(lazy_details->children.size() == 1);
  CHECK(lazy_details->children[0].kind == markdown::Block::Kind::PARAGRAPH);
  lazy_complete("stale body");
  settle(frame);
  CHECK(paint().find("stale body") == std::string::npos);

  // With the body present, a later open is an ordinary details toggle.
  press_summary();
  CHECK(view->is_collapsed(*lazy_details));
  press_summary();
  CHECK(not view->is_collapsed(*lazy_details));
  CHECK(lazy_opens == 1);
  CHECK(view->get_component_count() == 0);
  view->remove_listener(lazy_listener);

  // Empty completion clears the busy row; a late completion after the document
  // is replaced is a no-op.
  view->set_markdown("<details><summary>Empty</summary></details>");
  settle(frame);
  auto *empty_details = *view->get_block_at(0);
  auto empty_complete = std::function<void(std::string_view)> { };
  auto empty_listener = [&](DetailsOpenEvent &e) {
    if (e.block == empty_details and not empty_complete) {
      empty_complete = e.defer();
    }
  };
  view->add_listener(empty_listener);
  view->set_collapsed(*empty_details, false);
  settle(frame);
  CHECK(empty_complete and view->get_component_count() == 1);
  empty_complete(std::string_view { });
  settle(frame);
  CHECK(view->get_component_count() == 0);
  CHECK(not view->is_collapsed(*empty_details));
  CHECK(empty_details->children.empty());
  view->remove_listener(empty_listener);

  view->set_markdown("<details><summary>Late</summary></details>");
  settle(frame);
  auto *late_details = *view->get_block_at(0);
  auto late_complete = std::function<void(std::string_view)> { };
  auto late_listener = [&](DetailsOpenEvent &e) {
    if (e.block == late_details and not late_complete) {
      late_complete = e.defer();
    }
  };
  view->add_listener(late_listener);
  view->set_collapsed(*late_details, false);
  settle(frame);
  CHECK(late_complete and view->get_component_count() == 1);
  view->set_markdown("replacement");
  settle(frame);
  CHECK(view->get_component_count() == 0);
  late_complete("late body");
  settle(frame);
  CHECK(paint().find("replacement") != std::string::npos);
  CHECK(paint().find("late body") == std::string::npos);
  view->remove_listener(late_listener);

  // A listener may complete synchronously while the event is fired.
  view->set_markdown("<details><summary>Sync</summary></details>");
  settle(frame);
  auto *sync_details = *view->get_block_at(0);
  auto sync_listener = [&](DetailsOpenEvent &e) {
    if (e.block == sync_details and e.block->children.empty()) {
      if (auto complete = e.defer()) {
        complete("instant body");
      }
    }
  };
  view->add_listener(sync_listener);
  view->set_collapsed(*sync_details, false);
  settle(frame);
  CHECK(not view->is_collapsed(*sync_details));
  CHECK(view->get_component_count() == 0);
  CHECK(paint().find("instant body") != std::string::npos);
  view->remove_listener(sync_listener);

  // Loading and completion keep the viewport's scroll position.
  auto lazy_tall = std::string { };
  for (int i = 0; i < 6; ++i) {
    lazy_tall += "before " + std::to_string(i) + "\n\n";
  }
  lazy_tall += "<details><summary>Scroll lazy</summary></details>\n\n";
  for (int i = 0; i < 6; ++i) {
    lazy_tall += "after " + std::to_string(i) + "\n\n";
  }
  view->set_markdown(lazy_tall);
  settle(frame);
  auto scroll_outline = view->build_outline();
  markdown::Block const *scroll_details = nullptr;
  for (auto const &child : scroll_outline.children) {
    if (child.kind == markdown::OutlineKind::DETAILS) {
      scroll_details = child.block;
    }
  }
  CHECK(scroll_details);
  view->scroll_to_block(scroll_details);
  settle(frame);
  auto scroll_y = pane->get_viewport()->get_view_position().y;
  CHECK(scroll_y > 0);
  auto scroll_complete = std::function<void(std::string_view)> { };
  auto scroll_listener = [&](DetailsOpenEvent &e) {
    if (e.block == scroll_details and not scroll_complete) {
      scroll_complete = e.defer();
    }
  };
  view->add_listener(scroll_listener);
  view->set_collapsed(*scroll_details, false);
  settle(frame);
  CHECK(scroll_complete);
  CHECK(pane->get_viewport()->get_view_position().y == scroll_y);
  scroll_complete("loaded line one\n\nloaded line two\n\nloaded line three");
  settle(frame);
  CHECK(pane->get_viewport()->get_view_position().y == scroll_y);
  view->remove_listener(scroll_listener);

  // ---- the lazy details busy row is configurable ----
  auto const braille_frames = std::array<std::string_view, 4> { "⠋", "⠙", "⠹", "⠸" };
  view->set_details_loading_label("thinking");
  view->set_details_loading_frames(std::span<std::string_view const>(braille_frames));
  view->set_markdown("<details><summary>Configurable</summary></details>");
  settle(frame);
  auto *config_details = *view->get_block_at(0);
  auto config_complete = std::function<void(std::string_view)> { };
  auto config_listener = [&](DetailsOpenEvent &e) {
    if (e.block == config_details and not config_complete) {
      config_complete = e.defer();
    }
  };
  view->add_listener(config_listener);
  view->set_collapsed(*config_details, false);
  settle(frame);
  CHECK(config_complete and view->get_component_count() == 1);
  auto config_metrics = screen.get_text_metrics();
  auto config_width = [&](std::string_view label) {
    auto width = 0;
    for (auto frame : braille_frames) {
      width = std::max(width, config_metrics->get_width(frame));
    }
    return width + config_metrics->get_char_width(' ') + config_metrics->get_width(label);
  };
  auto config_busy = std::dynamic_pointer_cast<BusyIndicator>(view->get_component(0));
  CHECK(config_busy and config_busy->is_running());
  CHECK(config_busy->get_width() == config_width("thinking"));
  CHECK(config_busy->get_height() == config_metrics->get_line_height());
  auto config_stream = paint();
  CHECK(config_stream.find("thinking") != std::string::npos);
  CHECK(config_stream.find("⠋") != std::string::npos);
  // Changing the label while loading re-measures and repaints the row.
  view->set_details_loading_label("loading more");
  settle(frame);
  CHECK(view->get_component_count() == 1);
  config_busy = std::dynamic_pointer_cast<BusyIndicator>(view->get_component(0));
  CHECK(config_busy and config_busy->is_running());
  CHECK(config_busy->get_width() == config_width("loading more"));
  CHECK(config_busy->get_height() == config_metrics->get_line_height());
  auto widened = paint();
  CHECK(widened.find("loading more") != std::string::npos);
  CHECK(widened.find("thinking") == std::string::npos);
  config_complete("configured body");
  settle(frame);
  CHECK(view->get_component_count() == 0);
  CHECK(paint().find("configured body") != std::string::npos);
  view->remove_listener(config_listener);

  // A foreground override applies while loading; nullopt restores the lookup.
  view->set_details_loading_label("fg");
  view->set_details_loading_foreground(Color { 1, 2, 3 });
  view->set_markdown("<details><summary>Color</summary></details>");
  settle(frame);
  auto *color_details = *view->get_block_at(0);
  auto color_complete = std::function<void(std::string_view)> { };
  auto color_listener = [&](DetailsOpenEvent &e) {
    if (e.block == color_details and not color_complete) {
      color_complete = e.defer();
    }
  };
  view->add_listener(color_listener);
  view->set_collapsed(*color_details, false);
  settle(frame);
  auto color_busy = std::dynamic_pointer_cast<BusyIndicator>(view->get_component(0));
  auto const color_override = std::optional<Color> { Color { 1, 2, 3 } };
  CHECK(color_busy and color_busy->get_foreground_color() == color_override);
  CHECK(paint().find("\x1b[38;2;1;2;3m") != std::string::npos);
  view->set_details_loading_foreground(std::nullopt);
  settle(frame);
  color_busy = std::dynamic_pointer_cast<BusyIndicator>(view->get_component(0));
  auto default_foreground = laf::LookAndFeel::get<std::optional<Color>>(view.get(), "MarkdownView.ForegroundColor");
  CHECK(color_busy and color_busy->get_foreground_color() == default_foreground);
  color_complete(std::string_view { });
  settle(frame);
  CHECK(view->get_component_count() == 0);
  CHECK(not view->is_collapsed(*color_details));
  CHECK(color_details->children.empty());
  view->remove_listener(color_listener);

  // Empty frames and label are allowed and still form one busy row.
  view->set_details_loading_label({ });
  view->set_details_loading_frames(std::span<std::string_view const> { });
  view->set_markdown("<details><summary>Blank</summary></details>");
  settle(frame);
  auto *blank_details = *view->get_block_at(0);
  auto blank_complete = std::function<void(std::string_view)> { };
  auto blank_listener = [&](DetailsOpenEvent &e) {
    if (e.block == blank_details and not blank_complete) {
      blank_complete = e.defer();
    }
  };
  view->add_listener(blank_listener);
  view->set_collapsed(*blank_details, false);
  settle(frame);
  auto blank_busy = std::dynamic_pointer_cast<BusyIndicator>(view->get_component(0));
  CHECK(blank_busy and blank_busy->get_height() == config_metrics->get_line_height());
  CHECK(blank_busy->get_width() == 0);
  blank_complete(std::string_view { });
  settle(frame);
  CHECK(view->get_component_count() == 0);
  view->remove_listener(blank_listener);

  // Restore the defaults for the remaining tests.
  auto const default_frames = std::array<std::string_view, 4> { "|", "/", "-", "\\" };
  view->set_details_loading_frames(std::span<std::string_view const>(default_frames));
  view->set_details_loading_foreground(std::nullopt);

  // Toggling a details block keeps the viewport's scroll position even when
  // the collapsed content shrinks the document below the old viewport bottom.
  frame->set_size(Dimension { 40, 8 });
  settle(frame);
  {
    view->set_markdown(
        "<details open>\n<summary>Fold</summary>\n\n"
        "body one\n\nbody two\n\nbody three\n\nbody four\n\n"
        "</details>\n\n"
        "after one\n\nafter two\n\nafter three\n\nafter four\n\nafter five\n");
    settle(frame);
    auto details_outline = view->build_outline();
    auto *details_block = details_outline.children[0].block;
    auto *after_four = details_outline.children[details_outline.children.size() - 2].block;
    CHECK(details_block and after_four);
    view->scroll_to_block(after_four);
    settle(frame);
    auto viewport = pane->get_viewport();
    auto const scroll_top = viewport->get_view_position().y;
    CHECK(scroll_top > 0);
    view->set_collapsed(*details_block, true);
    settle(frame);
    CHECK(view->is_collapsed(*details_block));
    CHECK(viewport->get_view_position().y == scroll_top);
    view->set_collapsed(*details_block, false);
    settle(frame);
    CHECK(not view->is_collapsed(*details_block));
    CHECK(viewport->get_view_position().y == scroll_top);

    // The auto-scroll follow keeps the same scroll position through a toggle.
    auto long_markdown = std::string { };
    for (int i = 0; i < 12; ++i) {
      long_markdown += "before " + std::to_string(i) + "\n\n";
    }
    long_markdown += "<details open>\n<summary>Auto fold</summary>\n\nfolded body\n\n</details>\n\n";
    for (int i = 0; i < 12; ++i) {
      long_markdown += "after " + std::to_string(i) + "\n\n";
    }
    view->set_markdown(long_markdown);
    settle(frame);
    auto auto_outline = view->build_outline();
    markdown::Block const *auto_details = nullptr;
    for (auto const &child : auto_outline.children) {
      if (child.kind == markdown::OutlineKind::DETAILS) {
        auto_details = child.block;
      }
    }
    CHECK(auto_details);
    view->set_auto_scroll(true);
    settle(frame);
    auto const follow_top = viewport->get_view_position().y;
    CHECK(follow_top > 0);
    view->set_collapsed(*auto_details, true);
    settle(frame);
    CHECK(view->is_collapsed(*auto_details));
    CHECK(viewport->get_view_position().y == follow_top);
    view->set_collapsed(*auto_details, false);
    settle(frame);
    CHECK(not view->is_collapsed(*auto_details));
    CHECK(viewport->get_view_position().y == follow_top);
    view->set_auto_scroll(false);
  }
  frame->set_size(screen.get_size());
  settle(frame);

  // A drag selects cells; Copy writes the selection and Select All covers the
  // document including the blank line between blocks.
  view->set_markdown("alpha beta\n\nsecond line");
  settle(frame);
  auto chat_press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), 0, 0, false };
  view->dispatch_event(chat_press);
  auto drag = MouseDragEvent { view, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, 5, 0 };
  view->dispatch_event(drag);
  settle(frame);
  auto selection_stream = paint();
  CHECK(selection_stream.find("\x1b[48;2;1;2;3m") != std::string::npos);
  CHECK(selection_stream.find("\x1b[38;2;4;5;6m") != std::string::npos);
  auto chat_release = MousePressEvent { view, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 5, 0, false };
  view->dispatch_event(chat_release);
  Clipboard::set_text("");
  view->copy();
  CHECK(Clipboard::get_text() == "alpha");
  CHECK(view->selected_text() == "alpha");
  view->select_all();
  view->copy();
  CHECK(Clipboard::get_text() == "alpha beta\n\nsecond line");
  CHECK(view->selected_text() == "alpha beta\n\nsecond line");
  view->clear_selection();
  CHECK(not view->has_selection());
  CHECK(view->selected_text().empty());

  // The keyboard path selects all and copies with the terminal-safe chord.
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  auto select_key = KeyEvent { frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_A, InputEvent::CTRL_DOWN };
  frame->dispatch_event(select_key);
  settle(frame);
  CHECK(view->has_selection());
  Clipboard::set_text("");
  auto copy_key = KeyEvent { frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_INSERT, InputEvent::CTRL_DOWN };
  frame->dispatch_event(copy_key);
  CHECK(Clipboard::get_text() == "alpha beta\n\nsecond line");
  Clipboard::set_text("");
  auto ctrl_c_key = KeyEvent { frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_C, InputEvent::CTRL_DOWN };
  frame->dispatch_event(ctrl_c_key);
  CHECK(Clipboard::get_text() == "alpha beta\n\nsecond line");
  Clipboard::set_text("");
  auto typed_ctrl_c = KeyEvent { frame, Char { char32_t(0x03) }, InputEvent::NO_MODIFIERS };
  frame->dispatch_event(typed_ctrl_c);
  CHECK(Clipboard::get_text() == "alpha beta\n\nsecond line");
  view->clear_selection();
  auto typed_ctrl_a = KeyEvent { frame, Char { char32_t(0x01) }, InputEvent::NO_MODIFIERS };
  frame->dispatch_event(typed_ctrl_a);
  CHECK(view->has_selection());

  laf::LookAndFeel::get_current()->load_theme({ });

  // ---- the outline and the navigation geometry stay in step ----
  frame->set_size(Dimension { 40, 8 });
  settle(frame);
  view->set_markdown(
      "# Top\n\n"
      "first paragraph\n\n"
      "second paragraph\n\n"
      "> quoted one\n"
      ">\n"
      "> quoted two\n\n"
      "# Second\n\n"
      "last paragraph\n");
  settle(frame);
  auto outline = view->build_outline();
  CHECK(outline.children.size() == 2);
  CHECK(outline.children[0].kind == markdown::OutlineKind::SECTION);
  CHECK(outline.children[0].title == "Top");
  CHECK(outline.children[0].level == 1);

  markdown::Block const *quoted_two = nullptr;
  for (auto const &node : outline.children[0].children) {
    if (node.kind != markdown::OutlineKind::QUOTE) {
      continue;
    }
    for (auto const &child : node.children) {
      if (child.title == "quoted two") {
        quoted_two = child.block;
      }
    }
  }
  CHECK(quoted_two != nullptr);
  view->scroll_to_block(quoted_two);
  settle(frame);
  auto position = pane->get_viewport()->get_view_position().y;
  CHECK(position > 0);
  CHECK(view->get_block_at(position) == quoted_two);

  // The first heading scrolls back to the top and maps to itself.
  view->scroll_to_block(outline.children[0].block);
  settle(frame);
  CHECK(pane->get_viewport()->get_view_position().y == 0);
  CHECK(view->get_block_at(0) == outline.children[0].block);

  frame->set_size(screen.get_size());
  settle(frame);

  // ---- selection and context accessors ----
  auto context_press = [&](int x, int y) {
    auto press = MousePressEvent { view, MousePressEvent::MOUSE_PRESSED, MouseEvent::RIGHT_BUTTON, InputEvent::RIGHT_BUTTON_DOWN, x, y, false };
    view->dispatch_event(press);
  };
  auto block_y = [&](markdown::Block const *block) {
    for (auto y = 0; y < view->get_preferred_size().height; ++y) {
      if (auto candidate = view->get_block_at(y); candidate and *candidate == block) {
        return y;
      }
    }
    return -1;
  };

  // selected_text is the rendered plain text: markup is gone, and no
  // selection means an empty string.
  view->set_markdown("alpha **beta**");
  settle(frame);
  view->select_all();
  CHECK(view->selected_text() == "alpha beta");
  view->clear_selection();
  CHECK(view->selected_text().empty());

  // A non-empty selection wins over the context point; without a selection
  // the block under the context point is returned.
  view->set_markdown("first block\n\nsecond block");
  settle(frame);
  auto precedence_outline = view->build_outline();
  CHECK(precedence_outline.children.size() == 2);
  auto const second_y = block_y(precedence_outline.children[1].block);
  CHECK(second_y >= 0);
  view->select_all();
  context_press(0, second_y);
  CHECK(view->context_text() == view->selected_text());
  CHECK(view->context_text().find("first block") != std::string::npos);
  view->clear_selection();
  CHECK(view->context_text() == "second block");

  // A child block inside a fenced div is read on its own, not as the whole
  // outer block.
  view->set_markdown("::: owner\nfirst child\n\nsecond child\n:::");
  settle(frame);
  auto div_outline = view->build_outline();
  CHECK(div_outline.children.size() == 1 and div_outline.children[0].kind == markdown::OutlineKind::DIV);
  CHECK(div_outline.children[0].children.size() == 2);
  auto const child_y = block_y(div_outline.children[0].children[1].block);
  CHECK(child_y >= 0);
  context_press(0, child_y);
  CHECK(view->context_text() == "second child");

  // Link spans contribute their visible label, never the target URI.
  view->set_markdown("[click me](https://example.com) after");
  settle(frame);
  context_press(0, 0);
  CHECK(view->context_text() == "click me after");
  CHECK(view->context_text().find("https://") == std::string::npos);

  // A code block joins its lines; a table contributes its cells' text.
  view->set_markdown("```\nline one\nline two\n```");
  settle(frame);
  context_press(0, 0);
  CHECK(view->context_text() == "line one\nline two");

  view->set_markdown("| Head | Other |\n| --- | --- |\n| [cell](https://cell.example) | value |");
  settle(frame);
  context_press(0, 0);
  CHECK(view->context_text() == "Head Other\ncell value");

  // Images and rules contribute no text.
  view->set_markdown("![alt](missing.png)");
  settle(frame);
  context_press(0, 0);
  CHECK(view->context_text().empty());

  view->set_markdown("---");
  settle(frame);
  context_press(0, 0);
  CHECK(view->context_text().empty());

  // context_link copies the target under the context point; off the link it
  // is empty, and the copy survives a repaint or document change.
  view->set_markdown("[go](https://plain.example) plain");
  settle(frame);
  context_press(0, 0);
  CHECK(view->context_link() == "https://plain.example");
  auto const copied_link = view->context_link();
  auto const char_width = std::max(1, screen.get_text_metrics()->get_char_width('M'));
  context_press(6 * char_width, 0);
  CHECK(view->context_link().empty());
  view->set_markdown("replaced");
  settle(frame);
  CHECK(copied_link == "https://plain.example");
  CHECK(view->context_link().empty());

  // A link inside a table cell is hit-tested through the table child, and a
  // popup trigger there opens the view's menu with the view's context point.
  view->set_markdown("| H |\n| --- |\n| [cell](https://cell.example) |");
  settle(frame);
  auto context_table = std::dynamic_pointer_cast<Table>(view->get_component(0));
  CHECK(context_table != nullptr);
  auto context_metrics = screen.get_text_metrics();
  auto context_step = context_metrics->get_line_height();
  auto context_cell_bounds = context_table->get_cell_bounds(0, 0);
  auto context_link_x = context_cell_bounds.x + context_table->get_cell_text_x(0, 0) + std::max(1, context_metrics->get_char_width('M') / 2);
  auto context_link_y = context_cell_bounds.y + context_step / 2;
  auto cell_context_press = MousePressEvent { context_table, MousePressEvent::MOUSE_PRESSED, MouseEvent::RIGHT_BUTTON, InputEvent::RIGHT_BUTTON_DOWN, context_link_x, context_link_y, true };
  context_table->dispatch_event(cell_context_press);
  CHECK(view->context_link() == "https://cell.example");
  if (auto popup = view->get_component_popup_menu()) {
    popup->set_visible(false);
  }

  frame->set_visible(false);

  // A fresh view has no context point: context_link is empty and context_text
  // falls back to the selection caret's block. Without a layout there is no
  // block to read, and an empty document has no text.
  auto bare = make_component<MarkdownView>();
  bare->set_markdown("text");
  CHECK(bare->context_text().empty());
  auto fallback_frame = make_component<Frame>();
  fallback_frame->set_size({ 40, 8 });
  auto fallback = make_component<MarkdownView>();
  fallback->set_markdown("[first](https://first.example)\n\nsecond block");
  fallback_frame->add(fallback);
  fallback_frame->set_visible(true);
  settle(fallback_frame);
  CHECK(fallback->context_text() == "first");
  CHECK(fallback->selected_text().empty());
  CHECK(fallback->context_link().empty());
  fallback->set_markdown("");
  settle(fallback_frame);
  CHECK(fallback->context_text().empty());
  CHECK(fallback->context_link().empty());
  fallback_frame->set_visible(false);
  std::cout.rdbuf(old_cout);
}
