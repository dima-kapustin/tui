#include <tui++/util/PaintSnapshot.h>

#include <tui++/Palette.h>
#include <tui++/Screen.h>
#include <tui++/terminal/text/TextScreen.h>
#include <tui++/util/utf-8.h>

#include <algorithm>
#include <iostream>
#include <sstream>
#include <string>

namespace tui::util {

namespace {

std::string color_text(std::optional<Color> const &color) {
  if (not color) {
    return "-";
  }
  return std::to_string(color->red()) + "," + std::to_string(color->green()) + "," + std::to_string(color->blue());
}

std::string attributes_text(Attributes const &attributes) {
  auto text = std::string { };
  auto append = [&text](char const *name) {
    if (not text.empty()) {
      text += "|";
    }
    text += name;
  };
  if (attributes & Attribute::STANDOUT) {
    append("STANDOUT");
  }
  if (attributes & Attribute::BOLD) {
    append("BOLD");
  }
  if (attributes & Attribute::DIM) {
    append("DIM");
  }
  if (attributes & Attribute::ITALIC) {
    append("ITALIC");
  }
  if (attributes & Attribute::UNDERLINE) {
    append("UNDERLINE");
  }
  if (attributes & Attribute::BLINK) {
    append("BLINK");
  }
  if (attributes & Attribute::INVERSE) {
    append("INVERSE");
  }
  if (attributes & Attribute::INVISIBLE) {
    append("INVISIBLE");
  }
  if (attributes & Attribute::CROSSED_OUT) {
    append("CROSSED_OUT");
  }
  if (attributes & Attribute::DOUBLE_UNDERLINE) {
    append("DOUBLE_UNDERLINE");
  }
  return text.empty() ? "-" : text;
}

}

PaintSnapshot::PaintSnapshot(Dimension size) :
    size(size), cells(std::size_t(std::max(0, size.width) * std::max(0, size.height))) {
}

PaintSnapshot::Cell const& PaintSnapshot::at(int x, int y) const {
  static Cell const blank;
  if (x < 0 or y < 0 or x >= this->size.width or y >= this->size.height) {
    return blank;
  }
  return this->cells[std::size_t(y * this->size.width + x)];
}

PaintSnapshot::Cell& PaintSnapshot::at(int x, int y) {
  return this->cells[std::size_t(y * this->size.width + x)];
}

PaintSnapshot PaintSnapshot::capture(Dimension size) {
  auto *text = dynamic_cast<TextScreen*>(&screen);
  if (not text) {
    return { };
  }
  auto stream = std::ostringstream { };
  auto *previous = std::cout.rdbuf(stream.rdbuf());
  text->clear();
  screen.refresh();
  std::cout.flush();
  std::cout.rdbuf(previous);
  return decode(stream.str(), size);
}

PaintSnapshot PaintSnapshot::decode(std::string_view stream, Dimension size) {
  auto snapshot = PaintSnapshot { size };
  if (size.width <= 0 or size.height <= 0) {
    return snapshot;
  }

  auto row = 0;
  auto column = 0;
  auto foreground = std::optional<Color> { };
  auto background = std::optional<Color> { };
  auto attributes = Attributes { };
  auto clamp_row = [&] {
    row = std::clamp(row, 0, size.height - 1);
  };
  auto clamp_column = [&] {
    column = std::clamp(column, 0, size.width - 1);
  };
  auto put = [&](std::string_view glyph, int width) {
    clamp_row();
    clamp_column();
    if (width == 2 and column + 1 < size.width) {
      auto &cell = snapshot.at(column, row);
      cell.glyph = std::string(glyph);
      cell.foreground = foreground;
      cell.background = background;
      cell.attributes = attributes;
      cell.continuation = false;
      auto &next = snapshot.at(column + 1, row);
      next = Cell { };
      next.background = background;
      next.attributes = attributes;
      next.continuation = true;
      column += 2;
      return;
    }
    if (width <= 0 and column > 0) {
      // A combining mark joins the glyph it follows.
      snapshot.at(column - 1, row).glyph.append(glyph);
      return;
    }
    auto &cell = snapshot.at(column, row);
    cell.glyph = std::string(glyph);
    cell.foreground = foreground;
    cell.background = background;
    cell.attributes = attributes;
    cell.continuation = false;
    column += 1;
  };
  auto clear_row = [&](int y) {
    for (auto x = 0; x < size.width; ++x) {
      snapshot.at(x, y) = Cell { };
    }
  };
  auto clear_to_end = [&] {
    for (auto x = std::max(0, column); x < size.width; ++x) {
      snapshot.at(x, row) = Cell { };
    }
  };

  auto i = std::size_t { 0 };
  while (i < stream.size()) {
    auto c = static_cast<unsigned char>(stream[i]);
    if (c == 0x1B) {
      if (i + 1 >= stream.size()) {
        break;
      }
      auto next = stream[i + 1];
      if (next == '[') {
        i += 2;
        auto params = std::vector<int> { };
        auto parameter = 0;
        auto have_parameter = false;
        auto private_sequence = false;
        while (i < stream.size()) {
          auto d = static_cast<unsigned char>(stream[i]);
          if (d == '?') {
            private_sequence = true;
            ++i;
          } else if (d >= '0' and d <= '9') {
            parameter = parameter * 10 + (d - '0');
            have_parameter = true;
            ++i;
          } else if (d == ';') {
            params.push_back(have_parameter ? parameter : 0);
            parameter = 0;
            have_parameter = false;
            ++i;
          } else {
            break;
          }
        }
        if (i >= stream.size()) {
          break;
        }
        auto selector = stream[i++];
        if (have_parameter) {
          params.push_back(parameter);
        }
        if (private_sequence) {
          continue;
        }
        switch (selector) {
        case 'm': {
          auto index = std::size_t { 0 };
          while (index < params.size()) {
            auto code = params[index];
            if (code == 0) {
              foreground.reset();
              background.reset();
              attributes = { };
            } else if (code == 1) {
              attributes |= Attribute::BOLD;
            } else if (code == 2) {
              attributes |= Attribute::DIM;
            } else if (code == 3) {
              attributes |= Attribute::ITALIC;
            } else if (code == 4) {
              attributes |= Attribute::UNDERLINE;
            } else if (code == 5) {
              attributes |= Attribute::BLINK;
            } else if (code == 7) {
              attributes |= Attribute::INVERSE;
            } else if (code == 8) {
              attributes |= Attribute::INVISIBLE;
            } else if (code == 9) {
              attributes |= Attribute::CROSSED_OUT;
            } else if (code == 21) {
              attributes |= Attribute::DOUBLE_UNDERLINE;
            } else if (code == 22) {
              attributes &= ~(Attribute::BOLD | Attribute::DIM);
            } else if (code == 23) {
              attributes &= ~Attribute::ITALIC;
            } else if (code == 24) {
              attributes &= ~(Attribute::UNDERLINE | Attribute::DOUBLE_UNDERLINE);
            } else if (code == 25) {
              attributes &= ~Attribute::BLINK;
            } else if (code == 27) {
              attributes &= ~Attribute::INVERSE;
            } else if (code == 28) {
              attributes &= ~Attribute::INVISIBLE;
            } else if (code == 29) {
              attributes &= ~Attribute::CROSSED_OUT;
            } else if (code >= 30 and code <= 37) {
              foreground = palette::ANSI16[std::size_t(code - 30)];
            } else if (code == 39) {
              foreground.reset();
            } else if (code >= 40 and code <= 47) {
              background = palette::ANSI16[std::size_t(code - 40)];
            } else if (code == 49) {
              background.reset();
            } else if (code >= 90 and code <= 97) {
              foreground = palette::ANSI16[std::size_t(code - 90 + 8)];
            } else if (code >= 100 and code <= 107) {
              background = palette::ANSI16[std::size_t(code - 100 + 8)];
            } else if ((code == 38 or code == 48) and index + 1 < params.size()) {
              auto mode = params[index + 1];
              if (mode == 2 and index + 4 < params.size()) {
                auto color = Color { params[index + 2], params[index + 3], params[index + 4] };
                (code == 38 ? foreground : background) = color;
                index += 4;
              } else if (mode == 5 and index + 2 < params.size()) {
                auto nth = size_t(params[index + 2]);
                auto color = nth < palette::XTERM256.size() ? palette::XTERM256[nth] : Color { 0, 0, 0 };
                (code == 38 ? foreground : background) = color;
                index += 2;
              }
            }
            ++index;
          }
          break;
        }
        case 'H':
        case 'f':
          row = (params.size() > 0 ? std::max(1, params[0]) : 1) - 1;
          column = (params.size() > 1 ? std::max(1, params[1]) : 1) - 1;
          clamp_row();
          clamp_column();
          break;
        case 'A':
          row -= params.empty() ? 1 : params[0];
          clamp_row();
          break;
        case 'B':
          row += params.empty() ? 1 : params[0];
          clamp_row();
          break;
        case 'C':
          column += params.empty() ? 1 : params[0];
          clamp_column();
          break;
        case 'D':
          column -= params.empty() ? 1 : params[0];
          clamp_column();
          break;
        case 'G':
          column = (params.empty() ? 1 : std::max(1, params[0])) - 1;
          clamp_column();
          break;
        case 'd':
          row = (params.empty() ? 1 : std::max(1, params[0])) - 1;
          clamp_row();
          break;
        case 'J':
          if (params.empty() or params[0] == 0) {
            clear_to_end();
            for (auto y = row + 1; y < size.height; ++y) {
              clear_row(y);
            }
          } else if (params[0] == 2 or params[0] == 3) {
            for (auto y = 0; y < size.height; ++y) {
              clear_row(y);
            }
          }
          break;
        case 'K':
          if (params.empty() or params[0] == 0) {
            clear_to_end();
          } else if (params[0] == 2) {
            clear_row(row);
          }
          break;
        default:
          break;
        }
        continue;
      }
      if (next == ']') {
        // OSC: ends at BEL or ST.
        i += 2;
        while (i < stream.size()) {
          if (stream[i] == '\x07') {
            ++i;
            break;
          }
          if (stream[i] == '\x1B' and i + 1 < stream.size() and stream[i + 1] == '\\') {
            i += 2;
            break;
          }
          ++i;
        }
        continue;
      }
      // Any other escape: skip the one following byte.
      i += 2;
      continue;
    }

    if (c == '\r') {
      column = 0;
      ++i;
      continue;
    }
    if (c == '\n') {
      ++row;
      clamp_row();
      ++i;
      continue;
    }
    if (c == '\b') {
      column = std::max(0, column - 1);
      ++i;
      continue;
    }
    if (c < 0x20) {
      ++i;
      continue;
    }

    auto code = char32_t { };
    auto length = util::utf8_char_decode(stream.data() + i, stream.size() - i, &code);
    if (length == 0) {
      ++i;
      continue;
    }
    auto width = util::unicode::glyph_width(code);
    put(stream.substr(i, length), width);
    i += length;
  }

  return snapshot;
}

std::string PaintSnapshot::to_text() const {
  auto text = std::string { };
  for (auto y = 0; y < this->size.height; ++y) {
    if (y) {
      text += '\n';
    }
    for (auto x = 0; x < this->size.width; ++x) {
      auto const &cell = this->at(x, y);
      text += cell.continuation ? std::string(" ") : cell.glyph;
    }
  }
  return text;
}

std::string PaintSnapshot::to_styled_text() const {
  auto text = std::string { };
  for (auto y = 0; y < this->size.height; ++y) {
    if (y) {
      text += '\n';
    }
    for (auto x = 0; x < this->size.width; ++x) {
      auto const &cell = this->at(x, y);
      text += cell.continuation ? std::string(" ") : cell.glyph;
    }
    for (auto x = 0; x < this->size.width; ++x) {
      auto const &cell = this->at(x, y);
      auto const default_attributes = Attributes { };
      if (cell.foreground or cell.background or not(cell.attributes == default_attributes)) {
        text += " ";
        text += std::to_string(x);
        text += ":";
        text += color_text(cell.foreground);
        text += "/";
        text += color_text(cell.background);
        text += "/";
        text += attributes_text(cell.attributes);
      }
    }
  }
  return text;
}

}
