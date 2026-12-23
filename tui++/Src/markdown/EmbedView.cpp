#include "EmbedView.h"

#include <tui++/BusyIndicator.h>
#include <tui++/Graphics.h>
#include <tui++/MarkdownView.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/ComponentUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace tui {

namespace {

std::string bracket(Char const &symbol) {
  return "[" + std::string(std::string_view(symbol)) + "]";
}

}

// The embed box's look and interactions: the caption row paints the title left
// and the maximize/restore glyph right; the border is installed from the
// theme, so a title shorter than the column is elided before the glyph. The
// delegate also owns:
//   - the left press on the glyph that toggles the host's maximized block;
//   - the wheel that scrolls the content pane and is consumed at its limit
//     while maximized, so the host pane stays still.
class EmbedViewUI final: public laf::ComponentUI {
  EmbedView *view = nullptr;
  MousePressedListener mouse_pressed_listener;
  MouseWheeledListener mouse_wheel_listener;

public:
  void install_ui(std::shared_ptr<Component> const &c) override {
    ComponentUI::install_ui(c);
    this->view = static_cast<EmbedView *>(c.get());
    laf::LookAndFeel::install(c.get(), "Opaque", true);
    laf::LookAndFeel::install_border(c.get(), "EmbedView.Border");
    auto weak_component = std::weak_ptr<Component> { c };
    this->mouse_pressed_listener = forward_to_ui<EmbedViewUI>(weak_component, &EmbedViewUI::mouse_pressed);
    this->mouse_wheel_listener = forward_to_ui<EmbedViewUI>(weak_component, &EmbedViewUI::mouse_wheel);
    c->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
    c->add_listener(this->mouse_wheel_listener);
  }

  void uninstall_ui(std::shared_ptr<Component> const &c) override {
    c->remove_listener(this->mouse_wheel_listener);
    c->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
    this->view = nullptr;
  }

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
    auto const &view = static_cast<EmbedView const &>(*c);
    auto metrics = screen.get_text_metrics();
    if (not metrics) {
      return;
    }
    auto const caption = view.caption_rect();
    if (caption.width <= 0 or caption.height <= 0) {
      return;
    }
    auto const background = laf::LookAndFeel::get<std::optional<Color>>(&view, "EmbedView.Caption.BackgroundColor");
    auto const foreground = laf::LookAndFeel::get<std::optional<Color>>(&view, "EmbedView.Caption.ForegroundColor");
    if (background) {
      g.set_background_color(*background);
      g.fill_rect(caption);
    }
    if (foreground) {
      g.set_foreground_color(*foreground);
    } else if (auto const &color = view.get_foreground_color()) {
      g.set_foreground_color(*color);
    }
    auto const glyph = view.current_glyph();
    auto const pad = std::max(1, metrics->get_char_width(' '));
    auto const glyph_width = glyph.empty() ? 0 : metrics->get_width(glyph);
    auto const title_width = std::max(0, caption.width - glyph_width - 2 * pad);
    if (not view.title.empty() and title_width > 0) {
      auto const text = metrics->elide(view.title, title_width);
      if (not text.empty()) {
        g.draw_string(text, caption.x + pad, caption.y);
      }
    }
    if (not glyph.empty()) {
      g.draw_string(glyph, caption.x + std::max(0, caption.width - pad - glyph_width), caption.y);
    }
  }

private:
  void mouse_pressed(MousePressEvent &e) {
    if (not this->view or e.button != MouseEvent::LEFT_BUTTON or e.is_popup_trigger) {
      return;
    }
    if (this->view->glyph_rect().contains(e.x, e.y)) {
      e.consume();
      this->view->toggle_maximized();
    }
  }

  void mouse_wheel(MouseWheelEvent &e) {
    if (not this->view) {
      return;
    }
    // A wheel over the caption belongs to the content pane; while maximized
    // the block consumes it at the content's limit so the host pane stays
    // still.
    if (this->view->pane and this->view->pane->scroll_on_wheel(e)) {
      e.consume();
    } else if (this->view->is_maximized()) {
      e.consume();
    }
  }
};

EmbedView::EmbedView(markdown::Block const *block, std::string title, std::string source, std::string body, std::shared_ptr<EmbedState> state, markdown::EmbedOptions options) :
    block(block),
    title(std::move(title)),
    source(std::move(source)),
    body(std::move(body)),
    state(std::move(state)),
    options(std::move(options)) {
  set_name("embed block");
}

std::string EmbedView::to_string() const {
  return describe("embed block");
}

std::shared_ptr<laf::ComponentUI> EmbedView::create_ui() {
  return std::make_shared<EmbedViewUI>();
}

void EmbedView::init() {
  base::init();
  this->pane = make_component<ScrollPane>();
  this->pane->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED);
  this->pane->set_horizontal_scroll_bar_policy(ScrollPane::HORIZONTAL_SCROLLBAR_NEVER);
  if (auto bar = this->pane->get_vertical_scroll_bar()) {
    bar->set_focusable(false);
  }
  if (auto bar = this->pane->get_horizontal_scroll_bar()) {
    bar->set_focusable(false);
  }
  add(this->pane);

  if (this->state and this->state->loaded) {
    this->show_content();
    return;
  }
  static constexpr auto frames = std::array<std::string_view, 4> { "|", "/", "-", "\\" };
  this->busy = make_component<BusyIndicator>(std::string_view { }, std::span<std::string_view const> { frames });
  this->busy->set_running(true);
  this->pane->set_viewport_view(this->busy);
  this->start();
}

void EmbedView::start() {
  if (this->source.empty()) {
    if (this->state) {
      this->state->loaded = true;
      this->state->text = this->body;
    }
    this->show_content();
    return;
  }
  if (not this->options.loader) {
    if (this->state) {
      this->state->loaded = true;
      this->state->text.clear();
    }
    this->show_content();
    return;
  }
  auto state = this->state;
  auto weak = std::weak_ptr<EmbedView>(std::static_pointer_cast<EmbedView>(shared_from_this()));
  this->options.loader(this->source, [weak, state](std::string_view text) {
    if (not state) {
      return;
    }
    state->loaded = true;
    state->text.assign(text);
    if (auto view = weak.lock()) {
      view->show_content();
    }
  });
}

void EmbedView::show_content() {
  if (this->document or not this->pane) {
    return;
  }
  auto document = make_component<MarkdownView>();
  if (this->options.configure) {
    this->options.configure(*document);
  }
  document->set_markdown(this->state ? this->state->text : std::string { });
  this->document = document;
  if (this->busy) {
    this->busy->set_running(false);
    this->busy.reset();
  }
  this->pane->set_viewport_view(document);
  revalidate();
  repaint();
}

std::shared_ptr<MarkdownView> EmbedView::find_host() const {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto host = std::dynamic_pointer_cast<MarkdownView>(parent)) {
      return host;
    }
  }
  return { };
}

bool EmbedView::is_maximized() const {
  if (not this->block) {
    return false;
  }
  auto host = this->find_host();
  return host and host->is_block_maximized(*this->block);
}

std::string EmbedView::current_glyph() const {
  auto const maximized = this->is_maximized();
  auto const key = maximized ? "EmbedView.RestoreGlyph" : "EmbedView.MaximizeGlyph";
  auto const fallback = maximized ? bracket(Symbols::ARROW_DOWN) : bracket(Symbols::ARROW_UP);
  return laf::LookAndFeel::get<std::string>(this, key, fallback);
}

void EmbedView::toggle_maximized() {
  if (not this->block) {
    return;
  }
  auto host = this->find_host();
  if (not host) {
    return;
  }
  auto const maximize = not host->is_block_maximized(*this->block);
  if (not host->set_block_maximized(*this->block, maximize)) {
    return;
  }
  repaint();
  if (maximize and this->document) {
    this->document->request_focus(FocusEvent::Cause::ACTIVATION);
  }
}

Rectangle EmbedView::caption_rect() const {
  auto const insets = get_insets();
  auto metrics = screen.get_text_metrics();
  auto const line_height = metrics ? std::max(1, metrics->get_line_height()) : 1;
  auto const width = std::max(0, get_width() - insets.left - insets.right);
  auto const height = std::min(line_height, std::max(0, get_height() - insets.top - insets.bottom));
  return { insets.left, insets.top, width, height };
}

Rectangle EmbedView::content_rect() const {
  auto const insets = get_insets();
  auto metrics = screen.get_text_metrics();
  auto const line_height = metrics ? std::max(1, metrics->get_line_height()) : 1;
  auto const x = insets.left;
  auto const y = insets.top + line_height;
  auto const width = std::max(0, get_width() - insets.left - insets.right);
  auto const height = std::max(0, get_height() - y - insets.bottom);
  return { x, y, width, height };
}

Component::MouseHit EmbedView::find_mouse_event_target(Rectangle const &cell) const {
  // On the pixel backend the reported cell can be taller than the caption row
  // or sit off the cell grid, so a cell centred on the glyph also overlaps the
  // content pane below it; the pane's view is deeper and would otherwise win
  // the cell even though the pointer is on the glyph.
  auto const glyph = this->glyph_rect();
  auto const center_x = cell.x + cell.width / 2;
  auto const center_y = cell.y + cell.height / 2;
  if (glyph.width > 0 and glyph.height > 0 and glyph.contains(center_x, center_y)) {
    auto const overlap = cell & glyph;
    return MouseHit { const_cast<EmbedView *>(this)->shared_from_this(), 0, true, overlap.width * overlap.height };
  }
  return Component::find_mouse_event_target(cell);
}

Rectangle EmbedView::glyph_rect() const {
  auto metrics = screen.get_text_metrics();
  auto const glyph = this->current_glyph();
  if (not metrics or glyph.empty()) {
    return { };
  }
  auto const caption = this->caption_rect();
  auto const pad = std::max(1, metrics->get_char_width(' '));
  auto const width = metrics->get_width(glyph);
  return { caption.x + std::max(0, caption.width - pad - width), caption.y, width, caption.height };
}

void EmbedView::do_layout() {
  base::do_layout();
  if (not this->pane) {
    return;
  }
  auto const area = this->content_rect();
  this->pane->set_bounds(area.x, area.y, area.width, area.height);
}

}
