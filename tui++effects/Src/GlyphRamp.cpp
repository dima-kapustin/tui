#include <tui++/effects/GlyphRamp.h>

#include <tui++/CharIterator.h>

#include <algorithm>
#include <cstdint>

namespace tui::effects {

GlyphRamp::GlyphRamp(std::vector<Char> symbols) :
    symbols(std::move(symbols)) {
}

GlyphRamp::GlyphRamp(std::string_view symbols) {
  for (auto &&ch : to_chars(symbols)) {
    this->symbols.push_back(ch);
  }
}

Char GlyphRamp::at(double progress) const {
  if (this->symbols.empty()) {
    return Char { ' ' };
  }
  auto const clamped = std::clamp(progress, 0.0, 1.0);
  auto const index = std::min(this->symbols.size() - 1, std::size_t(clamped * double(this->symbols.size())));
  return this->symbols[index];
}

GlyphRamp GlyphRamp::shades() {
  return GlyphRamp { "\xE2\x96\x88\xE2\x96\x93\xE2\x96\x92\xE2\x96\x91" };
}

GlyphRamp GlyphRamp::blocks() {
  return GlyphRamp { "\xE2\x96\x81\xE2\x96\x82\xE2\x96\x83\xE2\x96\x84\xE2\x96\x85\xE2\x96\x86\xE2\x96\x87\xE2\x96\x88" };
}

GlyphRamp GlyphRamp::ascii() {
  return GlyphRamp { "@#+:. " };
}

}
