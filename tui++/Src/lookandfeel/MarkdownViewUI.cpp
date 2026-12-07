#include <tui++/lookandfeel/MarkdownViewUI.h>

#include <tui++/Border.h>
#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/MarkdownView.h>
#include <tui++/Viewport.h>

#include <tui++/border/LineBorder.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cctype>
#include <functional>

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

void MarkdownViewUI::install_ui(std::shared_ptr<Component> const &c) {
  this->view = static_cast<MarkdownView *>(c.get());
  // A theme nests the tables the view paints under MarkdownView { Table {
  // ... } }; the view's own keys keep their names through the stripped
  // scope lookup.
  c->set_client_property(LookAndFeel::SCOPE_PROPERTY, std::string("MarkdownView"));
  this->change_listener = std::bind(&MarkdownViewUI::state_changed, this, std::placeholders::_1);
  this->view->add_listener(this->change_listener);
  if (auto viewport = this->view->get_viewport()) {
    this->last_position = std::max(0, viewport->get_view_position().y);
    this->has_last_position = true;
  }
  this->auto_scroll_was_on = this->view->auto_scroll;
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "MarkdownView.BackgroundColor", "MarkdownView.ForegroundColor");
}

void MarkdownViewUI::uninstall_ui(std::shared_ptr<Component> const &) {
  if (this->view) {
    this->view->remove_listener(this->change_listener);
  }
  this->view = nullptr;
  this->change_listener = { };
}

void MarkdownViewUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &view = static_cast<MarkdownView const &>(*c);
  auto background = view.get_background_color().value_or(Color { 0, 0, 0 });
  auto foreground = view.get_foreground_color().value_or(Color { WHITE_COLOR });
  auto link_color = LookAndFeel::get<Color>(&view, "MarkdownView.LinkForegroundColor", Color { 0, 0, 255 });
  auto code_background = LookAndFeel::get<Color>(&view, "MarkdownView.CodeBackgroundColor", Color { 64, 64, 64 });
  auto code_foreground = LookAndFeel::get<Color>(&view, "MarkdownView.CodeForegroundColor", Color { WHITE_COLOR });
  auto quote_border = LookAndFeel::get_border(&view, "MarkdownView.QuoteBar");
  auto marker_color = LookAndFeel::get<Color>(&view, "MarkdownView.MarkerForegroundColor", Color { GRAY_COLOR });
  auto rule_color = LookAndFeel::get<Color>(&view, "MarkdownView.RuleColor", Color { GRAY_COLOR });
  auto image_border = LookAndFeel::get_border(&view, "MarkdownView.Image.Border");
  auto base_font = g.get_font();

  g.set_foreground_color(foreground);
  g.set_background_color(background);

  for (auto const &bar : view.quote_bars) {
    if (bar.empty() or not quote_border or not g.hit_clip_rect(bar)) {
      continue;
    }
    auto *line = dynamic_cast<LineBorder const *>(quote_border.get());
    if (not line) {
      continue;
    }
    g.set_background_color(background);
    g.set_foreground_color(line->get_line_color());
    g.set_stroke(line->get_stroke());
    // The line sits in the middle of the room its stroke reserves (one cell
    // on text, one to three pixels on sixel).
    g.draw_vline(bar.x + bar.width / 2, bar.y, bar.height);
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
      g.set_background_color(background);
      g.draw_hline(line.left, line.y, std::max(1, line.width));
      continue;
    }
    if (line.code) {
      g.set_background_color(code_background);
      g.fill_rect(line.left, line.y, std::max(1, line.width), step);
    }
    if (not line.marker.empty()) {
      g.set_foreground_color(marker_color);
      g.set_background_color(background);
      g.draw_string(line.marker, line.left, line.y, Attributes::NONE);
    }
    for (auto const &span : line.spans) {
      if (not g.hit_clip_rect(span.x, line.y, std::max(1, span.width), step)) {
        continue;
      }
      auto span_foreground = foreground;
      if (heading) {
        span_foreground = heading->foreground_color.value_or(foreground);
      }
      if (span.code) {
        span_foreground = code_foreground;
      }
      if (span.link) {
        span_foreground = link_color;
      }
      g.set_background_color(span.code ? code_background : background);
      g.set_foreground_color(span_foreground);

      auto attributes = span.attributes;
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
      g.set_hyperlink(span.link);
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
    image_graphics->set_background_color(background);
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
  auto const maximum = std::max(0, view.document_height - page);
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

}
