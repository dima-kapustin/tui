#include <tui++/Theme.h>

#include "theme/ThemeSyntax.h"

#include <tui++/Font.h>
#include <tui++/Insets.h>
#include <tui++/Point.h>
#include <tui++/Shadow.h>
#include <tui++/Stroke.h>
#include <tui++/border/BevelBorder.h>
#include <tui++/border/EtchedBorder.h>
#include <tui++/border/LineBorder.h>
#include <tui++/theme/BorderType.h>

#include <cctype>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

namespace {

using theme_syntax::is_identifier;
using theme_syntax::trim;

int hex_digit(char c) {
  if (c >= '0' and c <= '9') {
    return c - '0';
  }
  if (c >= 'a' and c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' and c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

bool parse_color(std::string_view text, Color &color) {
  if (text.size() != 7 or text.front() != '#') {
    return false;
  }
  int values[6];
  for (auto i = 0U; i != 6; ++i) {
    values[i] = hex_digit(text[i + 1]);
    if (values[i] < 0) {
      return false;
    }
  }
  color = Color { values[0] * 16 + values[1], values[2] * 16 + values[3], values[4] * 16 + values[5] };
  return true;
}

bool parse_ints(std::string_view text, std::vector<int> &values) {
  auto in = std::istringstream { std::string(text) };
  for (auto value = 0; in >> value;) {
    values.push_back(value);
  }
  return in.eof() and not values.empty();
}

bool parse_double(std::string_view text, double &value) {
  auto in = std::istringstream { std::string(text) };
  if (not (in >> value)) {
    return false;
  }
  return in.eof();
}

bool parse_stroke(std::string_view text, Stroke &stroke) {
  if (text == "LIGHT") {
    stroke = Stroke::LIGHT;
  } else if (text == "HEAVY") {
    stroke = Stroke::HEAVY;
  } else if (text == "DOUBLE") {
    stroke = Stroke::DOUBLE;
  } else if (text == "DASHED") {
    stroke = Stroke::DASHED;
  } else if (text == "BOLD") {
    stroke = Stroke::BOLD;
  } else {
    return false;
  }
  return true;
}

Font::Style parse_style(std::string_view text) {
  if (text == "BOLD") {
    return Font::BOLD;
  }
  if (text == "ITALIC") {
    return Font::ITALIC;
  }
  if (text == "BOLD_ITALIC") {
    return Font::BOLD | Font::ITALIC;
  }
  return Font::PLAIN;
}

}

bool Theme::load_file(std::string_view path) {
  auto file = std::ifstream { std::string(path) };
  if (not file) {
    return false;
  }
  auto buffer = std::stringstream { };
  buffer << file.rdbuf();
  load_text(buffer.str());
  return true;
}

void Theme::load_text(std::string_view text) {
  auto scopes = std::vector<std::string> { };
  auto symbols = Symbols { };
  for (auto offset = std::size_t { 0 }; offset <= text.size();) {
    auto end = text.find('\n', offset);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    auto line = trim(text.substr(offset, end - offset));
    offset = end + 1;

    if (line.empty() or line.starts_with("#") or line.starts_with("//")) {
      continue;
    }
    if (line == "}") {
      if (not scopes.empty()) {
        scopes.pop_back();
      }
      continue;
    }
    if (line.back() == '{') {
      auto header = trim(line.substr(0, line.size() - 1));
      auto separator = header.find(':');
      auto name = trim(header.substr(0, separator));
      if (not is_identifier(name)) {
        continue;
      }
      if (separator != std::string_view::npos) {
        auto type_name = trim(header.substr(separator + 1));
        auto type = symbol_type(type_name);
        if (type and scopes.empty()) {
          // A top-level declaration: its fields stay under the name, and the
          // symbol table says which value to compose when the name is used.
          // A color is one scalar and keeps it under Value.
          auto key = *type == Symbol::Type::COLOR ? std::string(name) + ".Value" : std::string(name);
          // A concrete border class is part of the value: an inheriting block
          // copies the field and builds the same subclass.
          if (tui::theme::is_border_type(type_name)) {
            put(key + ".Type", std::string(type_name));
          }
          symbols.insert_or_assign(std::string(name), Symbol { *type, std::move(key) });
          scopes.emplace_back(name);
          continue;
        }
        if (scopes.empty()) {
          if (auto symbol = symbols.find(std::string(type_name)); symbol != symbols.end()) {
            // A top-level alias of a declared value: same type, and the fields
            // are copied now so a later reference resolves in this pass.
            auto key = symbol->second.type == Symbol::Type::COLOR
                ? std::string(name) + ".Value"
                : std::string(name);
            if (symbol->second.type == Symbol::Type::COLOR) {
              if (auto color = get<std::optional<Color>>(symbol->second.key)) {
                put(key, *color);
              }
            } else {
              copy_block(symbol->second.key, key);
            }
            symbols.insert_or_assign(std::string(name), Symbol { symbol->second.type, std::move(key) });
            scopes.emplace_back(name);
            continue;
          }
        }
        if (name == "Border" and tui::theme::is_border_type(type_name)) {
          // An inline border block names its class in its header:
          // Border: BevelBorder { ... }. The field carries the class into an
          // inheriting block's copy.
          put(qualify(scopes, name) + ".Type", std::string(type_name));
          scopes.emplace_back(name);
          continue;
        }
        if (is_identifier(type_name)) {
          // A component block that inherits another block's properties:
          // DropDownButton: Button { ... }.
          this->bases.insert_or_assign(qualify(scopes, name), std::string(type_name));
          scopes.emplace_back(name);
          continue;
        }
      }
      scopes.emplace_back(name);
      continue;
    }

    auto separator = line.find(':');
    if (separator == std::string_view::npos) {
      continue;
    }
    auto key = trim(line.substr(0, separator));
    auto value = trim(line.substr(separator + 1));
    if (auto comment = value.find(" //"); comment != std::string_view::npos) {
      value = trim(value.substr(0, comment));
    }
    if (key.empty() or value.empty() or not is_identifier(key)) {
      continue;
    }

    if (scopes.empty()) {
      // A one-line declaration: `MyColor: Color #123456`.
      auto space = value.find(' ');
      if (space != std::string_view::npos) {
        auto type_name = trim(value.substr(0, space));
        if (auto type = symbol_type(type_name)) {
          auto declared = trim(value.substr(space + 1));
          if (not declared.empty()) {
            set_from_text(std::string(key), declared, symbols);
            symbols.insert_or_assign(std::string(key), Symbol { *type, std::string(key) });
            continue;
          }
        }
      }
    }

    set_from_text(qualify(scopes, key), value, symbols);
  }
  apply_inheritance();
  this->finalize();
}

std::shared_ptr<Border> Theme::get_border(std::string_view const &key) {
  if (is_none(key)) {
    return { };
  }
  // A border block names its class in the header: Border: BevelBorder { ... }.
  // A block without a class (a legacy `Border { ... }`) is a line border.
  if (has_fields(key)) {
    auto type_name = get<std::string>(field(key, "Type"), "");
    auto type = type_name.empty() ? tui::theme::border_type("LineBorder") : tui::theme::border_type(type_name);
    if (not type) {
      return { };
    }
    switch (type->kind) {
      case tui::theme::BorderKind::LINE: {
        auto stroke = Stroke::LIGHT;
        auto stroke_key = field(key, "Stroke");
        if (is_none(stroke_key)) {
          return { };
        }
        auto stroke_name = get<std::string>(stroke_key, "");
        if (stroke_name == "NONE") {
          return { };
        }
        if (not stroke_name.empty() and not parse_stroke(stroke_name, stroke)) {
          return { };
        }
        auto rounded = get<bool>(field(key, "Rounded"), false);
        return make_shared_resource<LineBorder>(stroke, get<std::optional<Color>>(field(key, "Color")), get<std::optional<Color>>(field(key, "BackgroundColor")), rounded);
      }
      case tui::theme::BorderKind::BEVEL: {
        auto bevel_type = BevelBorder::RAISED;
        auto bevel_name = get<std::string>(field(key, "BevelType"), std::string(tui::theme::border_field_default(*type, "BevelType")));
        if (bevel_name == "LOWERED") {
          bevel_type = BevelBorder::LOWERED;
        } else if (bevel_name != "RAISED") {
          return { };
        }
        auto highlight = get<std::optional<Color>>(field(key, "HighlightColor"));
        auto shadow = get<std::optional<Color>>(field(key, "ShadowColor"));
        auto highlight_outer = highlight.transform([](Color const &color) { return color.brighter(); });
        auto shadow_inner = shadow.transform([](Color const &color) { return color.brighter(); });
        return make_shared_resource<BevelBorder>(bevel_type, highlight_outer, highlight, shadow, shadow_inner);
      }
      case tui::theme::BorderKind::ETCHED: {
        auto etch_type = EtchedBorder::LOWERED;
        auto etch_name = get<std::string>(field(key, "EtchType"), std::string(tui::theme::border_field_default(*type, "EtchType")));
        if (etch_name == "RAISED") {
          etch_type = EtchedBorder::RAISED;
        } else if (etch_name != "LOWERED") {
          return { };
        }
        return make_shared_resource<EtchedBorder>(etch_type, get<std::optional<Color>>(field(key, "HighlightColor")), get<std::optional<Color>>(field(key, "ShadowColor")));
      }
    }
  }
  return get_lazy<Border>(key);
}

std::string Theme::resolve_base(std::string const &derived) const {
  auto found = this->bases.find(derived);
  if (found == this->bases.end()) {
    return { };
  }
  return theme_syntax::resolve_base(derived, found->second, [this](std::string_view path) {
    return has_path(path);
  });
}

void Theme::copy_block(std::string const &from, std::string const &to) {
  if (from.empty()) {
    return;
  }
  auto prefix = from + '.';
  auto copies = std::vector<std::pair<std::string, std::any>> { };
  for (auto &&entry : this->properties) {
    if (not entry.first.starts_with(prefix)) {
      continue;
    }
    auto target = to + entry.first.substr(from.size());
    if (this->properties.contains(target) or has_none_prefix(target)) {
      continue;
    }
    copies.emplace_back(std::move(target), entry.second);
  }
  for (auto &&[target, value] : copies) {
    this->properties.insert_or_assign(target, std::move(value));
  }
}

void Theme::apply_inheritance_block(std::string const &derived, std::unordered_set<std::string> &visiting, std::unordered_set<std::string> &done) {
  if (done.contains(derived) or not this->bases.contains(derived)) {
    return;
  }
  if (not visiting.insert(derived).second) {
    return; // an inheritance cycle: leave both blocks as they are
  }
  auto base = resolve_base(derived);
  if (not base.empty()) {
    apply_inheritance_block(base, visiting, done);
    copy_block(base, derived);
  }
  visiting.erase(derived);
  done.insert(derived);
}

void Theme::apply_inheritance() {
  auto visiting = std::unordered_set<std::string> { };
  auto done = std::unordered_set<std::string> { };
  for (auto const &entry : this->bases) {
    apply_inheritance_block(entry.first, visiting, done);
  }
  this->bases.clear();
}

std::optional<Theme::Symbol::Type> Theme::symbol_type(std::string_view name) {
  if (name == "Font") {
    return Symbol::Type::FONT;
  }
  if (name == "Shadow") {
    return Symbol::Type::SHADOW;
  }
  if (name == "Border") {
    return Symbol::Type::BORDER;
  }
  if (name == "Margin" or name == "Insets") {
    return Symbol::Type::MARGIN;
  }
  if (name == "Color") {
    return Symbol::Type::COLOR;
  }
  if (tui::theme::is_border_type(name)) {
    return Symbol::Type::BORDER;
  }
  return std::nullopt;
}

void Theme::set_from_text(std::string key, std::string_view value, Symbols const &symbols) {
  if (auto symbol = symbols.find(std::string(value)); symbol != symbols.end()) {
    switch (symbol->second.type) {
      case Symbol::Type::FONT:
        put(key, get<Font>(symbol->second.key, Font { }));
        return;
      case Symbol::Type::SHADOW:
        if (auto shadow = get<std::optional<Shadow>>(symbol->second.key)) {
          put(key, *shadow);
        } else {
          put(key, None { });
        }
        return;
      case Symbol::Type::BORDER:
        put(key, get_border(symbol->second.key));
        return;
      case Symbol::Type::MARGIN:
        put(key, get<Insets>(symbol->second.key, Insets { }));
        return;
      case Symbol::Type::COLOR:
        if (auto color = get<std::optional<Color>>(symbol->second.key)) {
          put(key, *color);
        } else {
          put(key, None { });
        }
        return;
    }
  }
  if (value == "none") {
    put(key, None { });
    return;
  }
  if (value == "true") {
    put(key, true);
    return;
  }
  if (value == "false") {
    put(key, false);
    return;
  }

  if (value.starts_with("line ")) {
    auto rest = trim(value.substr(5));
    auto space = rest.find(' ');
    auto stroke = Stroke { };
    if (not parse_stroke(trim(rest.substr(0, space)), stroke)) {
      return;
    }
    if (space == std::string_view::npos) {
      put(key, BorderFactory { [this, stroke] {
        return make_shared_resource<LineBorder>(stroke, std::optional<Color> { });
      } });
      return;
    }
    auto color = BLACK_COLOR;
    if (not parse_color(trim(rest.substr(space + 1)), color)) {
      return;
    }
    put(key, BorderFactory { [this, stroke, color] {
      return make_shared_resource<LineBorder>(stroke, color);
    } });
    return;
  }

  if (value.front() == '#') {
    auto space = value.find(' ');
    if (space == std::string_view::npos) {
      auto color = BLACK_COLOR;
      if (parse_color(value, color)) {
        put(key, make_resource(color));
      }
      return;
    }

    // A shadow: the color, then its opacity and offset (and an optional
    // spread).
    auto color = BLACK_COLOR;
    if (not parse_color(value.substr(0, space), color)) {
      return;
    }
    auto in = std::istringstream { std::string(trim(value.substr(space + 1))) };
    auto opacity = 0.5;
    auto dx = 2;
    auto dy = 1;
    auto spread = 0;
    if (not (in >> opacity >> dx >> dy)) {
      return;
    }
    in >> spread;
    put(key, make_resource<Shadow>(color, opacity, Point { dx, dy }, spread));
    return;
  }

  if (value.front() == '"') {
    auto close = value.find('"', 1);
    if (close == std::string_view::npos) {
      return;
    }
    auto family = std::string(value.substr(1, close - 1));
    auto rest = trim(value.substr(close + 1));
    if (rest.empty()) {
      put(key, family);
      return;
    }
    auto in = std::istringstream { std::string(rest) };
    auto size = 0;
    if (not (in >> size)) {
      put(key, std::string(value.substr(1, value.size() - 2)));
      return;
    }
    auto style = std::string { };
    in >> style;
    put(key, Font { std::move(family), size, parse_style(style) });
    return;
  }

  auto numbers = std::vector<int> { };
  if (parse_ints(value, numbers)) {
    if (numbers.size() == 1) {
      put(key, numbers[0]);
      return;
    }
    if (numbers.size() == 2) {
      put(key, Point { numbers[0], numbers[1] });
      return;
    }
    if (numbers.size() == 4) {
      put(key, make_resource<Insets>(numbers[0], numbers[1], numbers[2], numbers[3]));
      return;
    }
  }

  auto number = 0.0;
  if (parse_double(value, number)) {
    put(key, number);
    return;
  }

  put(key, std::string(value));
}

}
