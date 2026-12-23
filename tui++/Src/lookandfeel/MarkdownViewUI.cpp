#include <tui++/lookandfeel/MarkdownViewUI.h>

#include <tui++/Border.h>
#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/MarkdownView.h>
#include <tui++/Screen.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>

#include <tui++/border/LineBorder.h>
#include <tui++/event/EventListener.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SyntaxStyle.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <functional>
#include <limits>

namespace tui::laf {

namespace {

// ASCII uppercase for the caps heading style; a UTF-8 continuation byte is
// left alone (the C locale maps it to itself).
std::string upper_case(std::string_view text) {
  auto result = std::string(text);
  for (auto &c : result) {
    c = char(std::toupper(static_cast<unsigned char>(c)));
  }
  return result;
}

}

// The framework dispatches keys to windows, not to the focus owner, so the
// view registers a forwarder on its owning window while it is displayable.
class MarkdownViewUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<MarkdownView> view;

public:
  explicit KeyForwarder(std::weak_ptr<MarkdownView> const &view) :
      view(view) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto view = this->view.lock();
    if (view and KeyboardFocusManager::single->get_focus_owner() == view) {
      if (auto ui = view->get_ui()) {
        ui->key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto view = this->view.lock();
    if (view and KeyboardFocusManager::single->get_focus_owner() == view) {
      if (auto ui = view->get_ui()) {
        ui->key_typed(e);
      }
    }
  }
};

// A Component does not receive MOUSE_DRAG itself: the window dispatcher
// retargets drags to the press target for screen listeners. The view follows
// the text components' pattern and registers this observer for the duration
// of one press.
class MarkdownViewUI::DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
  std::weak_ptr<MarkdownView> view;

public:
  explicit DragObserver(std::weak_ptr<MarkdownView> const &view) :
      view(view) {
  }

  void event_dispatched(Event &e) override {
    auto view = this->view.lock();
    if (not view) {
      screen.remove_listener(shared_from_this());
      return;
    }
    auto ui = view->get_ui();
    if (not ui) {
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != view) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &mouse = static_cast<MouseDragEvent &>(e);
      ui->mouse_drag(mouse.x, mouse.y);
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      ui->mouse_release();
    }
  }
};

MarkdownViewUI::~MarkdownViewUI() {
  detach_from_window();
  unregister_drag_observer();
}

void MarkdownViewUI::install_ui(std::shared_ptr<Component> const &c) {
  this->view = static_cast<MarkdownView *>(c.get());
  // A theme nests the tables the view paints under MarkdownView { Table {
  // ... } }; the view's own keys keep their names through the stripped
  // scope lookup.
  c->set_client_property(LookAndFeel::SCOPE_PROPERTY, std::string("MarkdownView"));
  auto weak_component = std::weak_ptr<Component> { c };
  this->change_listener = forward_to_ui<MarkdownViewUI>(weak_component, &MarkdownViewUI::state_changed);
  this->mouse_pressed_listener = forward_to_ui<MarkdownViewUI>(weak_component, &MarkdownViewUI::mouse_pressed);
  this->mouse_released_listener = forward_to_ui<MarkdownViewUI>(weak_component, &MarkdownViewUI::mouse_released);
  this->mouse_clicked_listener = forward_to_ui<MarkdownViewUI>(weak_component, &MarkdownViewUI::mouse_clicked);
  this->mouse_moved_listener = forward_to_ui<MarkdownViewUI>(weak_component, &MarkdownViewUI::mouse_moved);
  this->mouse_overed_listener = forward_to_ui<MarkdownViewUI>(weak_component, &MarkdownViewUI::mouse_overed);
  this->view->add_listener(this->change_listener);
  this->view->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->view->add_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
  this->view->add_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
  this->view->add_listener(this->mouse_moved_listener);
  this->view->add_listener(this->mouse_overed_listener);
  if (auto viewport = this->view->get_viewport()) {
    this->last_position = std::max(0, viewport->get_view_position().y);
    this->has_last_position = true;
  }
  this->auto_scroll_was_on = this->view->auto_scroll;
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "MarkdownView.BackgroundColor", "MarkdownView.ForegroundColor");
  attach_to_window();
}

void MarkdownViewUI::uninstall_ui(std::shared_ptr<Component> const &) {
  detach_from_window();
  unregister_drag_observer();
  if (this->view) {
    this->view->remove_listener(this->mouse_overed_listener);
    this->view->remove_listener(this->mouse_moved_listener);
    this->view->remove_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
    this->view->remove_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
    this->view->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
    this->view->remove_listener(this->change_listener);
  }
  this->view = nullptr;
  this->change_listener = { };
}

void MarkdownViewUI::attach_to_window() {
  if (not this->view) {
    return;
  }
  auto window = this->view->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::static_pointer_cast<MarkdownView>(this->view->shared_from_this()));
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void MarkdownViewUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void MarkdownViewUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<MarkdownView const &>(*c);
  auto background = view.get_background_color().value_or(Color { 0, 0, 0 });
  auto foreground = view.get_foreground_color().value_or(Color { WHITE_COLOR });
  auto link_color = LookAndFeel::get<Color>(&view, "MarkdownView.LinkForegroundColor", Color { 0, 0, 255 });
  auto code_background = LookAndFeel::get<Color>(&view, "MarkdownView.CodeBackgroundColor", Color { 64, 64, 64 });
  auto code_foreground = LookAndFeel::get<Color>(&view, "MarkdownView.CodeForegroundColor", Color { WHITE_COLOR });
  auto quote_foreground = LookAndFeel::get<std::optional<Color>>(&view, "MarkdownView.QuoteForegroundColor");
  auto quote_background = LookAndFeel::get<std::optional<Color>>(&view, "MarkdownView.QuoteBackgroundColor");
  auto quote_border = LookAndFeel::get_border(&view, "MarkdownView.QuoteBar");
  auto marker_color = LookAndFeel::get<Color>(&view, "MarkdownView.MarkerForegroundColor", Color { GRAY_COLOR });
  auto rule_color = LookAndFeel::get<Color>(&view, "MarkdownView.RuleColor", Color { GRAY_COLOR });
  auto image_border = LookAndFeel::get_border(&view, "MarkdownView.Image.Border");
  auto selection_background = LookAndFeel::get<Color>(&view, "MarkdownView.SelectionBackgroundColor", Color { 44, 62, 102 });
  auto selection_foreground = LookAndFeel::get<Color>(&view, "MarkdownView.SelectionForegroundColor", WHITE_COLOR);
  auto base_font = g.get_font();

  // A token kind's theme style is resolved once per paint; a kind with no
  // value leaves the span's inherited colour in place.
  auto token_styles = std::array<std::optional<SyntaxStyle>, std::size_t(syntax::TokenKind::PREPROCESSOR) + 1> { };
  auto token_style = [&](syntax::TokenKind kind) -> SyntaxStyle const & {
    auto &slot = token_styles[std::size_t(kind)];
    if (not slot) {
      slot = get_syntax_style(&view, kind);
    }
    return *slot;
  };

  auto class_color = [&view](std::string const &name, std::string_view suffix) -> std::optional<Color> {
    if (name.empty()) {
      return std::nullopt;
    }
    return LookAndFeel::get<std::optional<Color>>(&view, MarkdownView::style_key(name, suffix));
  };
  auto callout_color = [&view](std::string const &kind, std::string_view suffix) -> std::optional<Color> {
    if (kind.empty()) {
      return std::nullopt;
    }
    return LookAndFeel::get<std::optional<Color>>(&view, MarkdownView::callout_key(kind, suffix));
  };
  auto class_border = [&view](std::string const &name) -> std::shared_ptr<Border> {
    if (name.empty()) {
      return { };
    }
    return LookAndFeel::get_border(&view, MarkdownView::style_key(name, "Border"));
  };
  auto box_background = [&](MarkdownView::StyledRect const &box) -> std::optional<Color> {
    auto color = callout_color(box.callout, "BackgroundColor");
    if (not color) {
      color = class_color(box.style_class, "BackgroundColor");
    }
    if (not color and box.quote) {
      color = quote_background;
    }
    return color;
  };

  g.set_foreground_color(foreground);
  g.set_background_color(background);

  // The boxes and bars sit under the text. A glyph drawn with no background
  // leaves the box colour in its cells (TextScreen::draw_char and the sixel
  // blit only overwrite a background when one is set).
  for (auto const &box : view.style_boxes) {
    if (box.bounds.empty() or not g.hit_clip_rect(box.bounds)) {
      continue;
    }
    if (auto color = box_background(box)) {
      g.set_background_color(*color);
      g.fill_rect(box.bounds);
    }
    // A role class may frame its bubble. A quote's own box keeps the bar
    // instead, so a quote nested in a role block is not framed twice.
    if (not box.quote) {
      if (auto border = class_border(box.style_class)) {
        border->paint_border(view, g, box.bounds.x, box.bounds.y, box.bounds.width, box.bounds.height);
      }
    }
  }

  for (auto const &bar : view.quote_bars) {
    if (bar.bounds.empty() or not quote_border or not g.hit_clip_rect(bar.bounds)) {
      continue;
    }
    auto *line = dynamic_cast<LineBorder const *>(quote_border.get());
    if (not line) {
      continue;
    }
    auto accent = callout_color(bar.callout, "BarColor");
    if (not accent) {
      accent = class_color(bar.style_class, "BarColor");
    }
    g.set_background_color(std::nullopt);
    g.set_foreground_color(accent ? accent : line->get_line_color());
    g.set_stroke(line->get_stroke());
    // The line sits in the middle of the room its stroke reserves (one cell
    // on text, one to three pixels on sixel).
    g.draw_vline(bar.bounds.x + bar.bounds.width / 2, bar.bounds.y, bar.bounds.height);
  }

  for (auto const &line : view.lines) {
    auto step = std::max(1, line.step);
    if (not g.hit_clip_rect(line.left, line.y, std::max(1, line.width), step)) {
      continue;
    }
    // A heading line carries its own font (a larger pixel size on the graphic
    // screen) and its style; a paragraph line uses the document's base font.
    auto heading = line.heading > 0 ? std::optional<MarkdownView::HeadingStyle> { view.get_heading_style(line.heading) } : std::nullopt;
    g.set_font(heading ? heading->font : base_font);
    if (line.rule) {
      g.set_stroke(Stroke::LIGHT);
      g.set_foreground_color(rule_color);
      g.set_background_color(std::nullopt);
      g.draw_hline(line.left, line.y, std::max(1, line.width));
      continue;
    }
    if (line.code) {
      g.set_background_color(code_background);
      g.fill_rect(line.left, line.y, std::max(1, line.width), step);
    }
    if (not line.marker.empty()) {
      g.set_foreground_color(marker_color);
      g.set_background_color(std::nullopt);
      g.draw_string(line.marker, line.left, line.y, Attributes::NONE);
    }
    auto line_foreground = foreground;
    if (line.quote) {
      line_foreground = quote_foreground.value_or(line_foreground);
    }
    if (not line.style_class.empty()) {
      line_foreground = class_color(line.style_class, "ForegroundColor").value_or(line_foreground);
    }
    if (not line.callout.empty()) {
      line_foreground = callout_color(line.callout, "ForegroundColor").value_or(line_foreground);
    }
    if (line.callout_title) {
      line_foreground = callout_color(line.callout, "TitleForegroundColor").value_or(line_foreground);
    }
    if (heading) {
      line_foreground = heading->foreground_color.value_or(line_foreground);
    }
    for (auto const &span : line.spans) {
      if (not g.hit_clip_rect(span.x, line.y, std::max(1, span.width), step)) {
        continue;
      }
      auto span_foreground = line_foreground;
      if (span.code) {
        span_foreground = code_foreground;
      }
      if (span.link) {
        span_foreground = link_color;
      }
      if (not span.style_class.empty()) {
        span_foreground = class_color(span.style_class, "ForegroundColor").value_or(span_foreground);
      }
      std::optional<Color> span_background;
      if (span.code) {
        span_background = code_background;
      }
      if (not span.style_class.empty()) {
        if (auto color = class_color(span.style_class, "BackgroundColor")) {
          span_background = color;
        }
      }
      auto const *token = span.syntax != syntax::TokenKind::NONE ? &token_style(span.syntax) : nullptr;
      if (token and token->foreground) {
        span_foreground = *token->foreground;
      }
      if (token and token->background) {
        span_background = *token->background;
      }
      g.set_background_color(span_background);
      g.set_foreground_color(span_foreground);

      auto attributes = span.attributes;
      if (token) {
        attributes |= token->attributes;
      }
      if (line.callout_title) {
        attributes |= Attribute::BOLD;
      }
      if (span.link) {
        attributes |= Attribute::UNDERLINE;
      }
      if (span.link and span.link->get_uri() == view.hovered_link) {
        attributes |= Attribute::INVERSE;
      }
      if (heading) {
        if (heading->underline == MarkdownView::HeadingUnderline::SINGLE) {
          attributes &= ~(Attribute::UNDERLINE | Attribute::DOUBLE_UNDERLINE);
          attributes |= Attribute::UNDERLINE;
        } else if (heading->underline == MarkdownView::HeadingUnderline::DOUBLE) {
          attributes &= ~(Attribute::UNDERLINE | Attribute::DOUBLE_UNDERLINE);
          attributes |= Attribute::DOUBLE_UNDERLINE;
        }
      }
      auto text = std::string_view { span.text };
      auto upper = std::string { };
      if (heading and heading->caps) {
        upper = upper_case(span.text);
        text = upper;
      }
      g.set_hyperlink(terminal_hyperlink(span.link, view.osc8_links));
      g.draw_string(text, span.x, line.y, attributes);
      g.set_hyperlink(std::shared_ptr<Hyperlink const> { });
    }
  }

  g.set_font(base_font);
  for (auto const &image : view.images) {
    if (not g.hit_clip_rect(image.bounds)) {
      continue;
    }
    auto image_graphics = g.create(image.bounds);
    image_graphics->set_foreground_color(foreground);
    auto insets = image_border ? image_border->get_border_insets(view) : Insets { };
    auto inner = Rectangle { insets.left, insets.top, std::max(1, image.bounds.width - insets.width()), std::max(1, image.bounds.height - insets.height()) };
    if (image.image) {
      image_graphics->draw_image(*image.image, inner.x, inner.y, inner.width, inner.height);
    } else if (not image.alt.empty()) {
      image_graphics->draw_string(image.alt, inner.x, inner.y);
    }
    if (image_border) {
      image_border->paint_border(view, *image_graphics, 0, 0, image.bounds.width, image.bounds.height);
    }
  }

  if (view.has_selection()) {
    auto [start, end] = view.get_selection();
    for (auto const &line : view.lines) {
      auto step = std::max(1, line.step);
      if (line.y + step <= start.y or line.y > end.y) {
        continue;
      }
      if (line.spans.empty()) {
        continue;
      }
      auto first = line.spans.front().x;
      auto last = line.spans.back().x + line.spans.back().width;
      auto x0 = line.y <= start.y ? std::clamp(start.x, first, last) : first;
      auto x1 = line.y >= end.y ? std::clamp(end.x, first, last) : last;
      if (x1 <= x0 or not g.hit_clip_rect(x0, line.y, x1 - x0, step)) {
        continue;
      }
      auto heading = line.heading > 0 ? std::optional<MarkdownView::HeadingStyle> { view.get_heading_style(line.heading) } : std::nullopt;
      auto band = g.create(x0, line.y, x1 - x0, step);
      band->set_font(heading ? heading->font : base_font);
      band->set_background_color(selection_background);
      band->fill_rect(0, 0, x1 - x0, step);
      band->set_foreground_color(selection_foreground);
      for (auto const &span : line.spans) {
        auto attributes = span.attributes;
        if (span.syntax != syntax::TokenKind::NONE) {
          attributes |= token_style(span.syntax).attributes;
        }
        if (line.callout_title) {
          attributes |= Attribute::BOLD;
        }
        if (span.link) {
          attributes |= Attribute::UNDERLINE;
        }
        if (span.link and span.link->get_uri() == view.hovered_link) {
          attributes |= Attribute::INVERSE;
        }
        if (heading) {
          if (heading->underline == MarkdownView::HeadingUnderline::SINGLE) {
            attributes &= ~(Attribute::UNDERLINE | Attribute::DOUBLE_UNDERLINE);
            attributes |= Attribute::UNDERLINE;
          } else if (heading->underline == MarkdownView::HeadingUnderline::DOUBLE) {
            attributes &= ~(Attribute::UNDERLINE | Attribute::DOUBLE_UNDERLINE);
            attributes |= Attribute::DOUBLE_UNDERLINE;
          }
        }
        auto text = std::string_view { span.text };
        auto upper = std::string { };
        if (heading and heading->caps) {
          upper = upper_case(span.text);
          text = upper;
        }
        band->set_hyperlink(terminal_hyperlink(span.link, view.osc8_links));
        band->draw_string(text, span.x - x0, 0, attributes);
        band->set_hyperlink(std::shared_ptr<Hyperlink const> { });
      }
    }
  }
}

void MarkdownViewUI::state_changed(ChangeEvent &) {
  auto &view = *this->view;
  if (not view.auto_scroll) {
    this->auto_scroll_was_on = false;
    this->has_last_position = false;
    this->stop_following();
    return;
  }
  auto const first = not this->auto_scroll_was_on;
  this->auto_scroll_was_on = true;
  if (first) {
    this->has_last_position = false;
    this->follow_tail();
    view.measure_all();
    view.refresh_view_size();
  }

  auto viewport = view.get_viewport();
  if (not viewport) {
    return;
  }
  auto const position = std::max(0, viewport->get_view_position().y);
  auto const page = std::max(1, viewport->get_height());
  auto const maximum = std::max(0, viewport->get_view_size().height - page);
  // The end test comes first so a clamp after a shrink keeps following; an
  // upward move is the user (or the program) taking the view away.
  if (position >= maximum) {
    view.auto_scroll_active = true;
  } else if (this->has_last_position and position < this->last_position) {
    view.auto_scroll_active = false;
  }
  this->last_position = position;
  this->has_last_position = true;
  if (view.auto_scroll_active) {
    view.pin_to_end();
  }
}

void MarkdownViewUI::follow_tail() {
  this->view->auto_scroll_active = true;
  this->view->pin_to_end();
}

void MarkdownViewUI::stop_following() {
  this->view->auto_scroll_active = false;
}

void MarkdownViewUI::key_pressed(KeyEvent &e) {
  if (not this->view) {
    return;
  }
  auto &view = *this->view;
  auto viewport = view.get_viewport();
  if (not viewport or view.maximized_block) {
    return;
  }
  auto position = viewport->get_view_position();
  auto visible = Rectangle { position.x, position.y, viewport->get_width(), viewport->get_height() };
  auto step = std::max(1, view.line_height());
  auto page = view.get_scrollable_block_increment(visible, Orientation::VERTICAL);
  auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto code = e.get_key_code();
  if (ctrl and code == KeyEvent::VK_A) {
    view.select_all();
    e.consume();
    return;
  }
  if (ctrl and (code == KeyEvent::VK_C or code == KeyEvent::VK_INSERT)) {
    view.copy();
    e.consume();
    return;
  }
  if (shift) {
    auto point = view.selection_caret;
    if (not view.has_selection()) {
      point = view.selection_point_at(visible.x, visible.y);
      view.selection_anchor = point;
    }
    auto handled = true;
    switch (code) {
      case KeyEvent::VK_UP:
        point.y -= step;
        break;
      case KeyEvent::VK_DOWN:
        point.y += step;
        break;
      case KeyEvent::VK_PAGE_UP:
        point.y -= page;
        break;
      case KeyEvent::VK_PAGE_DOWN:
        point.y += page;
        break;
      case KeyEvent::VK_HOME:
        point.x = 0;
        break;
      case KeyEvent::VK_END:
        point.x = std::numeric_limits<int>::max();
        break;
      case KeyEvent::VK_LEFT:
        point = view.selection_point_at(std::max(0, std::min(point.x, std::max(0, view.get_width() - 1)) - view.cell_width()), point.y);
        break;
      case KeyEvent::VK_RIGHT:
        point = view.selection_point_at(std::min(std::max(0, view.get_width() - 1), point.x + view.cell_width()), point.y);
        break;
      default:
        handled = false;
        break;
    }
    if (handled) {
      if (point.y > view.document_height) {
        view.ensure_measured_below(point.y + step, std::max(1, viewport->get_height()));
      }
      point.y = std::clamp(point.y, 0, std::max(0, view.document_height - step));
      view.set_selection(view.selection_anchor, point);
      view.scroll_selection_to_visible();
      e.consume();
      return;
    }
  }

  // The rows below the lazy measure frontier are not part of the content size
  // yet; measure them before the viewport clamps the new position.
  auto page_height = std::max(1, viewport->get_height());
  auto ensure_scroll_target = [&](int target_y) {
    view.ensure_measured_below(target_y, page_height);
  };

  switch (e.get_key_code()) {
    case KeyEvent::VK_UP:
      viewport->set_view_position(position.x, position.y - step);
      break;
    case KeyEvent::VK_DOWN:
      ensure_scroll_target(position.y + step);
      viewport->set_view_position(position.x, position.y + step);
      break;
    case KeyEvent::VK_PAGE_UP:
      viewport->set_view_position(position.x, position.y - page);
      break;
    case KeyEvent::VK_PAGE_DOWN:
      ensure_scroll_target(position.y + page);
      viewport->set_view_position(position.x, position.y + page);
      break;
    case KeyEvent::VK_HOME:
      viewport->set_view_position(position.x, 0);
      break;
    case KeyEvent::VK_END:
      // The end is only known after measuring every block; like Ctrl+End in
      // a text area, the explicit jump pays for the full scan. The jump alone
      // does not opt in to following the tail.
      view.measure_all();
      view.refresh_view_size();
      viewport->set_view_position(position.x, viewport->get_view_size().height);
      break;
    default:
      return;
  }
  e.consume();
}

void MarkdownViewUI::key_typed(KeyEvent &e) {
  if (not this->view) {
    return;
  }
  switch (e.get_key_char().get_code()) {
    case 0x01:
      this->view->select_all();
      e.consume();
      break;
    case 0x03:
      this->view->copy();
      e.consume();
      break;
    default:
      break;
  }
}

void MarkdownViewUI::mouse_pressed(MousePressEvent &e) {
  if (not this->view or e.id != MousePressEvent::MOUSE_PRESSED) {
    return;
  }
  auto &view = *this->view;
  // The last press is where the keyboard popup trigger opens and where Select
  // Block and the context accessors look; the point is kept raw so link and
  // table hit-testing see the exact pointer cell. The popup trigger itself
  // leaves the selection alone (the menu opens after this handler runs).
  auto point = view.selection_point_at(e.x, e.y);
  view.context_point = { e.x, e.y };
  view.context_point_set = true;
  if (e.is_popup_trigger) {
    return;
  }
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
  view.selection_dragged = false;
  view.link_press = false;
  if (ctrl and view.activate_link(e.x, e.y)) {
    // The link owns the Ctrl+click; the caret and the selection stay where
    // they were.
    view.request_focus(FocusEvent::Cause::ACTIVATION);
    e.consume();
    return;
  }
  auto const on_link = not view.find_link(e.x, e.y).empty();
  if (not ctrl and not shift) {
    if (view.link_activation == MarkdownView::LinkActivation::CLICK and on_link) {
      view.link_press = true;
    } else if (auto *block = view.toggle_at(e.x, e.y)) {
      view.request_focus(FocusEvent::Cause::ACTIVATION);
      view.set_collapsed(*block, not view.is_collapsed(*block));
      e.consume();
      return;
    }
  }
  if (shift) {
    view.set_selection(view.has_selection() ? view.selection_anchor : view.selection_caret, point);
  } else {
    view.set_selection(point, point);
  }
  this->register_drag_observer();
  view.request_focus(FocusEvent::Cause::ACTIVATION);
  e.consume();
}

void MarkdownViewUI::mouse_released(MousePressEvent &) {
  this->mouse_release();
}

void MarkdownViewUI::mouse_clicked(MouseClickEvent &e) {
  if (not this->view) {
    return;
  }
  auto &view = *this->view;
  view.request_focus(FocusEvent::Cause::ACTIVATION);
  auto const pressed_on_link = view.link_press;
  view.link_press = false;
  if (view.selection_dragged) {
    // The gesture was a selection drag; its release must not open a link the
    // pointer happened to cross.
    view.selection_dragged = false;
    e.consume();
    return;
  }
  if (view.link_activation == MarkdownView::LinkActivation::CLICK and pressed_on_link and
      e.button == MouseEvent::LEFT_BUTTON and view.activate_link(e.x, e.y)) {
    e.consume();
    return;
  }
  // Ctrl+press already ran the link; a plain click is the selection gesture
  // unless CLICK mode consumed it above.
}

void MarkdownViewUI::mouse_moved(MouseMoveEvent &e) {
  if (this->view) {
    this->view->set_hovered_link(this->view->find_link(e.x, e.y));
  }
}

void MarkdownViewUI::mouse_overed(MouseOverEvent &e) {
  if (this->view and e.type() == MouseOverEvent::MOUSE_EXITED) {
    this->view->set_hovered_link({ });
  }
}

void MarkdownViewUI::mouse_drag(int x, int y) {
  if (not this->view or not this->drag_observer) {
    return;
  }
  auto &view = *this->view;
  view.selection_dragged = true;
  view.link_press = false;
  // A drag past the viewport edge scrolls one line per event; the next event's
  // local y is already the new content position.
  if (auto viewport = view.get_viewport()) {
    auto position = viewport->get_view_position();
    auto page = std::max(1, viewport->get_height());
    if (y < position.y or y >= position.y + page) {
      auto target = y < position.y ? position.y - view.line_height() : position.y + view.line_height();
      view.ensure_measured_below(target, page);
      viewport->set_view_position(position.x, std::max(0, target));
    }
  }
  view.set_selection(view.selection_anchor, view.selection_point_at(x, y));
}

void MarkdownViewUI::mouse_release() {
  this->unregister_drag_observer();
}

void MarkdownViewUI::register_drag_observer() {
  if (not this->drag_observer and this->view) {
    this->drag_observer = std::make_shared<DragObserver>(std::static_pointer_cast<MarkdownView>(this->view->shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void MarkdownViewUI::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

}
