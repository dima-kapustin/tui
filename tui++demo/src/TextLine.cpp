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
    g.draw_string(this->lines[i], 0, int(i) * line_height);
  }
}

}
