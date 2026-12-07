#include <tui++/lookandfeel/MarkdownViewUI.h>

#include <tui++/Graphics.h>
#include <tui++/MarkdownView.h>
#include <tui++/Viewport.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <functional>

namespace tui::laf {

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
  auto heading_color = LookAndFeel::get<Color>(&view, "MarkdownView.HeadingForegroundColor", foreground);
  auto link_color = LookAndFeel::get<Color>(&view, "MarkdownView.LinkForegroundColor", Color { 0, 0, 255 });
  auto code_background = LookAndFeel::get<Color>(&view, "MarkdownView.CodeBackgroundColor", Color { 64, 64, 64 });
  auto code_foreground = LookAndFeel::get<Color>(&view, "MarkdownView.CodeForegroundColor", Color { WHITE_COLOR });
  auto quote_color = LookAndFeel::get<Color>(&view, "MarkdownView.QuoteBarColor", Color { GRAY_COLOR });
  auto marker_color = LookAndFeel::get<Color>(&view, "MarkdownView.MarkerForegroundColor", Color { GRAY_COLOR });
  auto rule_color = LookAndFeel::get<Color>(&view, "MarkdownView.RuleColor", Color { GRAY_COLOR });
  auto image_border = LookAndFeel::get<Color>(&view, "MarkdownView.ImageBorderColor", Color { GRAY_COLOR });
  auto step = std::max(1, view.line_height());

  g.set_foreground_color(foreground);
  g.set_background_color(background);

  for (auto const &bar : view.quote_bars) {
    if (not g.hit_clip_rect(bar)) {
      continue;
    }
    g.set_background_color(quote_color);
    g.fill_rect(bar);
  }

  for (auto const &line : view.lines) {
    if (not g.hit_clip_rect(line.left, line.y, std::max(1, line.width), step)) {
      continue;
    }
    if (line.rule) {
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
      g.set_foreground_color(line.heading > 0 ? marker_color : foreground);
      g.set_background_color(background);
      g.draw_string(line.marker, line.left, line.y, line.heading > 0 ? Attributes { Attribute::BOLD } : Attributes::NONE);
    }
    for (auto const &span : line.spans) {
      if (not g.hit_clip_rect(span.x, line.y, std::max(1, span.width), step)) {
        continue;
      }
      auto span_foreground = foreground;
      if (line.heading > 0) {
        span_foreground = heading_color;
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
      if (line.heading > 0) {
        attributes |= Attribute::BOLD;
        if (line.heading <= 2) {
          attributes |= Attribute::UNDERLINE;
        }
      }
      g.set_hyperlink(span.link);
      g.draw_string(span.text, span.x, line.y, attributes);
      g.set_hyperlink(std::shared_ptr<Hyperlink const> { });
    }
  }

  for (auto const &image : view.images) {
    if (not g.hit_clip_rect(image.bounds)) {
      continue;
    }
    auto image_graphics = g.create(image.bounds);
    image_graphics->set_background_color(background);
    image_graphics->set_foreground_color(image_border);
    image_graphics->draw_rect(0, 0, image.bounds.width, image.bounds.height);
    if (not image.alt.empty() and image.bounds.width > 1) {
      image_graphics->set_foreground_color(foreground);
      image_graphics->draw_string(image.alt, 1, image.bounds.height > 2 ? 1 : 0);
    }
    if (image.image) {
      image_graphics->draw_image(*image.image, 0, 0, image.bounds.width, image.bounds.height);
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
