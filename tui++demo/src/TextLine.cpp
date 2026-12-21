#include "TextLine.h"

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <algorithm>

using namespace tui;

namespace demo {

TextLine::TextLine(std::vector<std::string> lines) :
    lines(std::move(lines)) {
  measure();
}

void TextLine::set_lines(std::vector<std::string> lines) {
  if (this->lines == lines) {
    return;
  }
  this->lines = std::move(lines);
  measure();
  repaint();
}

void TextLine::set_text(std::string text) {
  if (this->lines.size() == 1 and this->lines[0] == text) {
    return;
  }
  this->lines = { std::move(text) };
  measure();
  repaint();
}

void TextLine::set_attributes(Attributes attributes) {
  if (this->attributes == attributes) {
    return;
  }
  this->attributes = attributes;
  repaint();
}

void TextLine::set_alignment(HorizontalAlignment alignment) {
  if (this->alignment == alignment) {
    return;
  }
  this->alignment = alignment;
  repaint();
}

void TextLine::update_ui() {
  Panel::update_ui();
  measure();
}

void TextLine::measure() {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto width = 0;
  for (auto const &line : this->lines) {
    width = std::max(width, metrics->get_width(line));
  }
  auto height = int(this->lines.size()) * metrics->get_line_height();
  set_preferred_size(tui::Dimension { width, height });
  // A long status or description must not claim the split's width.
  set_minimum_size(tui::Dimension { 0, height });
}

void TextLine::paint(tui::Graphics &g) {
  tui::Panel::paint(g);
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto line_height = metrics->get_line_height();
  for (auto i = size_t { 0 }; i != this->lines.size(); ++i) {
    auto width = metrics->get_width(this->lines[i]);
    auto x = 0;
    if (this->alignment == HorizontalAlignment::CENTER) {
      x = (get_width() - width) / 2;
    } else if (this->alignment == HorizontalAlignment::RIGHT or this->alignment == HorizontalAlignment::TRAILING) {
      x = get_width() - width;
    }
    g.draw_string(this->lines[i], std::max(0, x), int(i) * line_height, this->attributes);
  }
}

}
