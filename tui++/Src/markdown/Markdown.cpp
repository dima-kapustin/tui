#include <tui++/markdown/Markdown.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::markdown {

namespace {

constexpr std::size_t missing = std::string_view::npos;
constexpr int max_depth = 64;

// ---- text -----------------------------------------------------------------

bool is_space(char c) {
  return c == ' ' or c == '\t' or c == '\n' or c == '\r';
}

bool is_blank(std::string_view text) {
  for (char c : text) {
    if (c != ' ' and c != '\t' and c != '\r') {
      return false;
    }
  }
  return true;
}

bool is_ascii_alnum(unsigned char c) {
  return (c >= '0' and c <= '9') or (c >= 'a' and c <= 'z') or (c >= 'A' and c <= 'Z');
}

bool is_ascii_alpha(unsigned char c) {
  return (c >= 'a' and c <= 'z') or (c >= 'A' and c <= 'Z');
}

bool is_ascii_punct(char c) {
  static constexpr std::string_view punctuation = "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
  return punctuation.find(c) != missing;
}

std::string_view trim_left(std::string_view text) {
  while (not text.empty() and (text.front() == ' ' or text.front() == '\t' or text.front() == '\r' or text.front() == '\n')) {
    text.remove_prefix(1);
  }
  return text;
}

std::string_view trim_right(std::string_view text) {
  while (not text.empty() and (text.back() == ' ' or text.back() == '\t' or text.back() == '\r' or text.back() == '\n')) {
    text.remove_suffix(1);
  }
  return text;
}

std::string_view trim(std::string_view text) {
  return trim_right(trim_left(text));
}

std::size_t leading_spaces(std::string_view text) {
  auto count = std::size_t(0);
  while (count < text.size() and text[count] == ' ') {
    ++count;
  }
  return count;
}

std::string lowercase(std::string_view text) {
  auto out = std::string { };
  out.reserve(text.size());
  for (char c : text) {
    out += (c >= 'A' and c <= 'Z') ? char(c - 'A' + 'a') : c;
  }
  return out;
}

std::string uppercase(std::string_view text) {
  auto out = std::string { };
  out.reserve(text.size());
  for (char c : text) {
    out += (c >= 'a' and c <= 'z') ? char(c - 'a' + 'A') : c;
  }
  return out;
}

std::vector<std::string> split_lines(std::string_view text) {
  auto lines = std::vector<std::string> { };
  auto start = std::size_t(0);
  while (start < text.size()) {
    auto end = text.find('\n', start);
    auto stop = end == missing ? text.size() : end;
    auto line = std::string(text.substr(start, stop - start));
    if (not line.empty() and line.back() == '\r') {
      line.pop_back();
    }
    lines.push_back(std::move(line));
    if (end == missing) {
      break;
    }
    start = end + 1;
  }
  return lines;
}

std::string join_lines(std::vector<std::string> const &lines) {
  auto joined = std::string { };
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (i != 0) {
      joined += '\n';
    }
    joined += lines[i];
  }
  return joined;
}

// ---- entities -------------------------------------------------------------

std::string utf8_encode(std::uint32_t code) {
  auto out = std::string { };
  if (code < 0x80) {
    out += char(code);
  } else if (code < 0x800) {
    out += char(0xC0 | (code >> 6));
    out += char(0x80 | (code & 0x3F));
  } else if (code < 0x10000) {
    out += char(0xE0 | (code >> 12));
    out += char(0x80 | ((code >> 6) & 0x3F));
    out += char(0x80 | (code & 0x3F));
  } else {
    out += char(0xF0 | (code >> 18));
    out += char(0x80 | ((code >> 12) & 0x3F));
    out += char(0x80 | ((code >> 6) & 0x3F));
    out += char(0x80 | (code & 0x3F));
  }
  return out;
}

int decimal_digit(char c) {
  return c >= '0' and c <= '9' ? c - '0' : -1;
}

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

bool decode_entity_at(std::string_view text, std::size_t pos, std::string &decoded, std::size_t &after) {
  if (pos >= text.size() or text[pos] != '&') {
    return false;
  }
  auto semi = text.find(';', pos + 1);
  if (semi == missing or semi - pos > 32) {
    return false;
  }
  auto body = text.substr(pos + 1, semi - pos - 1);
  if (body.empty()) {
    return false;
  }
  if (body.front() == '#') {
    auto hex = body.size() > 1 and (body[1] == 'x' or body[1] == 'X');
    auto i = hex ? std::size_t(2) : std::size_t(1);
    if (i >= body.size()) {
      return false;
    }
    auto code = std::uint64_t(0);
    for (; i < body.size(); ++i) {
      auto digit = hex ? hex_digit(body[i]) : decimal_digit(body[i]);
      if (digit < 0) {
        return false;
      }
      code = code > 0x110000 ? code : code * (hex ? 16 : 10) + std::uint64_t(digit);
    }
    if (code == 0 or code > 0x10FFFF or (code >= 0xD800 and code <= 0xDFFF)) {
      code = 0xFFFD;
    }
    decoded = utf8_encode(std::uint32_t(code));
    after = semi + 1;
    return true;
  }
  if (body == "amp") {
    decoded = "&";
  } else if (body == "lt") {
    decoded = "<";
  } else if (body == "gt") {
    decoded = ">";
  } else if (body == "quot") {
    decoded = "\"";
  } else if (body == "apos") {
    decoded = "'";
  } else if (body == "nbsp") {
    decoded = "\xC2\xA0";
  } else {
    return false;
  }
  after = semi + 1;
  return true;
}

std::string decode_entities(std::string_view text) {
  auto out = std::string { };
  auto i = std::size_t(0);
  while (i < text.size()) {
    std::string decoded;
    std::size_t after = 0;
    if (text[i] == '&' and decode_entity_at(text, i, decoded, after)) {
      out += decoded;
      i = after;
    } else {
      out += text[i++];
    }
  }
  return out;
}

std::string unescape(std::string_view text) {
  auto out = std::string { };
  auto i = std::size_t(0);
  while (i < text.size()) {
    if (text[i] == '\\' and i + 1 < text.size() and is_ascii_punct(text[i + 1])) {
      out += text[i + 1];
      i += 2;
    } else {
      out += text[i++];
    }
  }
  return out;
}

// ---- HTML tags ------------------------------------------------------------

enum class TagKind { NONE, OPEN, CLOSE, COMMENT, OTHER };

struct Tag {
  TagKind kind = TagKind::NONE;
  std::string name;
  std::string attrs;
  std::size_t end = 0;
  bool self_closing = false;
};

bool is_name_char(unsigned char c) {
  return is_ascii_alnum(c) or c == '-' or c == '_';
}

bool is_void_tag(std::string_view name) {
  return name == "br" or name == "hr" or name == "img" or name == "meta" or name == "input" or name == "link" or
         name == "source" or name == "wbr";
}

Tag read_tag(std::string_view text, std::size_t pos) {
  auto tag = Tag { };
  auto const size = text.size();
  if (pos >= size or text[pos] != '<') {
    return tag;
  }
  if (text.compare(pos, 4, "<!--") == 0) {
    auto close = text.find("-->", pos + 4);
    tag.kind = TagKind::COMMENT;
    tag.end = close == missing ? size : close + 3;
    return tag;
  }
  if (pos + 1 < size and (text[pos + 1] == '!' or text[pos + 1] == '?')) {
    auto close = text.find('>', pos + 2);
    tag.kind = TagKind::OTHER;
    tag.end = close == missing ? size : close + 1;
    return tag;
  }
  auto closing = pos + 1 < size and text[pos + 1] == '/';
  auto i = pos + (closing ? std::size_t(2) : std::size_t(1));
  if (i >= size or not is_ascii_alpha(static_cast<unsigned char>(text[i]))) {
    return tag;
  }
  auto name_start = i;
  while (i < size and is_name_char(static_cast<unsigned char>(text[i]))) {
    ++i;
  }
  tag.name = lowercase(text.substr(name_start, i - name_start));
  auto attrs_start = i;
  char quote = 0;
  while (i < size) {
    auto c = text[i];
    if (quote != 0) {
      if (c == quote) {
        quote = 0;
      }
    } else if (c == '"' or c == '\'') {
      quote = c;
    } else if (c == '>') {
      break;
    }
    ++i;
  }
  if (i >= size) {
    return { };
  }
  tag.kind = closing ? TagKind::CLOSE : TagKind::OPEN;
  auto attrs = trim_right(text.substr(attrs_start, i - attrs_start));
  tag.self_closing = not attrs.empty() and attrs.back() == '/';
  if (tag.self_closing) {
    attrs.remove_suffix(1);
  }
  tag.attrs = std::string(trim(attrs));
  tag.end = i + 1;
  return tag;
}

struct AttributeMatch {
  bool found = false;
  std::string value;
};

AttributeMatch find_attribute(std::string_view attrs, std::string_view wanted) {
  auto i = std::size_t(0);
  while (i < attrs.size()) {
    while (i < attrs.size() and is_space(attrs[i])) {
      ++i;
    }
    if (i >= attrs.size()) {
      break;
    }
    auto name_start = i;
    while (i < attrs.size() and not is_space(attrs[i]) and attrs[i] != '=') {
      ++i;
    }
    auto name = attrs.substr(name_start, i - name_start);
    while (i < attrs.size() and is_space(attrs[i])) {
      ++i;
    }
    auto value = std::string { };
    if (i < attrs.size() and attrs[i] == '=') {
      ++i;
      while (i < attrs.size() and is_space(attrs[i])) {
        ++i;
      }
      if (i < attrs.size() and (attrs[i] == '"' or attrs[i] == '\'')) {
        auto quote = attrs[i++];
        auto value_start = i;
        while (i < attrs.size() and attrs[i] != quote) {
          ++i;
        }
        value.assign(attrs.substr(value_start, i - value_start));
        if (i < attrs.size()) {
          ++i;
        }
      } else {
        auto value_start = i;
        while (i < attrs.size() and not is_space(attrs[i])) {
          ++i;
        }
        value.assign(attrs.substr(value_start, i - value_start));
      }
    }
    auto lowered = lowercase(name);
    if (std::string_view(lowered) == wanted) {
      return { true, decode_entities(value) };
    }
  }
  return { };
}

std::string get_attribute(std::string_view attrs, std::string_view wanted) {
  return find_attribute(attrs, wanted).value;
}

bool has_attribute(std::string_view attrs, std::string_view wanted) {
  return find_attribute(attrs, wanted).found;
}

struct CloseMatch {
  bool found = false;
  std::size_t content_end = 0;
  std::size_t after = 0;
};

CloseMatch find_matching_close(std::string_view text, std::size_t from, std::string_view name) {
  auto depth = 1;
  auto i = from;
  while (i < text.size()) {
    auto lt = text.find('<', i);
    if (lt == missing) {
      break;
    }
    auto tag = read_tag(text, lt);
    if (tag.kind == TagKind::NONE) {
      i = lt + 1;
      continue;
    }
    if (tag.kind == TagKind::OPEN) {
      if (tag.name == name and not tag.self_closing and not is_void_tag(tag.name)) {
        ++depth;
      }
    } else if (tag.kind == TagKind::CLOSE and tag.name == name) {
      --depth;
      if (depth == 0) {
        return { true, lt, tag.end };
      }
    }
    i = tag.end;
  }
  return { };
}

std::size_t find_next_open(std::string_view text, std::size_t from, std::string_view name) {
  auto i = from;
  while (i < text.size()) {
    auto lt = text.find('<', i);
    if (lt == missing) {
      return missing;
    }
    auto tag = read_tag(text, lt);
    if (tag.kind == TagKind::OPEN and tag.name == name) {
      return lt;
    }
    i = tag.end > lt ? tag.end : lt + 1;
  }
  return missing;
}

bool is_block_tag(std::string_view name) {
  return name == "p" or name == "div" or name == "details" or name == "blockquote" or name == "pre" or name == "ul" or
         name == "ol" or name == "li" or name == "hr" or name == "table" or name == "thead" or name == "tbody" or
         name == "tr" or name == "th" or name == "td" or
         (name.size() == 2 and name[0] == 'h' and name[1] >= '1' and name[1] <= '6');
}

// ---- span attributes ------------------------------------------------------

// A class name becomes part of a theme key, so only ASCII letters, digits, '-'
// and '_' reach the lookup.
bool is_class_name(std::string_view name) {
  if (name.empty()) {
    return false;
  }
  for (char c : name) {
    if (not is_ascii_alnum(static_cast<unsigned char>(c)) and c != '-' and c != '_') {
      return false;
    }
  }
  return true;
}

struct ClassAttribute {
  bool ok = false;
  std::string name;
};

// Parses a Pandoc-style attribute list at `start` (`{...}`). The parser only
// reads the first class; ids and key=value pairs are validated and ignored.
bool parse_class_attribute(std::string_view text, std::size_t start, ClassAttribute &out, std::size_t &after) {
  if (start >= text.size() or text[start] != '{') {
    return false;
  }
  auto i = start + 1;
  auto result = ClassAttribute { };
  while (i < text.size()) {
    while (i < text.size() and is_space(text[i])) {
      ++i;
    }
    if (i >= text.size()) {
      return false;
    }
    if (text[i] == '}') {
      out = std::move(result);
      out.ok = true;
      after = i + 1;
      return true;
    }
    if (text[i] == '.') {
      ++i;
      auto name_start = i;
      while (i < text.size() and text[i] != '}' and not is_space(text[i])) {
        ++i;
      }
      auto name = text.substr(name_start, i - name_start);
      if (not is_class_name(name)) {
        return false;
      }
      if (result.name.empty()) {
        result.name.assign(name);
      }
      continue;
    }
    if (text[i] == '#') {
      ++i;
      auto name_start = i;
      while (i < text.size() and text[i] != '}' and not is_space(text[i])) {
        ++i;
      }
      if (i == name_start) {
        return false;
      }
      continue;
    }
    // key=value: the key is ignored, the value may be quoted.
    auto key_start = i;
    while (i < text.size() and (is_ascii_alnum(static_cast<unsigned char>(text[i])) or text[i] == '-' or text[i] == '_')) {
      ++i;
    }
    if (i == key_start or i >= text.size() or text[i] != '=') {
      return false;
    }
    ++i;
    if (i < text.size() and (text[i] == '"' or text[i] == '\'')) {
      auto quote = text[i++];
      while (i < text.size() and text[i] != quote) {
        ++i;
      }
      if (i >= text.size()) {
        return false;
      }
      ++i;
    } else {
      while (i < text.size() and text[i] != '}' and not is_space(text[i])) {
        ++i;
      }
    }
  }
  return false;
}

// The first valid class in an HTML class attribute.
std::string first_class(std::string_view classes) {
  auto i = std::size_t(0);
  while (i < classes.size()) {
    while (i < classes.size() and is_space(classes[i])) {
      ++i;
    }
    auto start = i;
    while (i < classes.size() and not is_space(classes[i])) {
      ++i;
    }
    auto name = classes.substr(start, i - start);
    if (is_class_name(name)) {
      return std::string(name);
    }
  }
  return { };
}

// ---- inline spans ---------------------------------------------------------

struct Style {
  Attributes attributes = Attributes::NONE;
  std::shared_ptr<Hyperlink const> link;
  bool code = false;
  std::string style_class;
};

bool same_link(std::shared_ptr<Hyperlink const> const &left, std::shared_ptr<Hyperlink const> const &right) {
  if (left == right) {
    return true;
  }
  if (not left or not right) {
    return false;
  }
  return *left == *right;
}

void add_span(std::vector<Span> &spans, Span span) {
  if (span.text.empty()) {
    return;
  }
  if (not spans.empty()) {
    auto &last = spans.back();
    if (last.text != "\n" and span.text != "\n" and last.attributes == span.attributes and last.code == span.code and
        last.style_class == span.style_class and same_link(last.link, span.link)) {
      last.text += span.text;
      return;
    }
  }
  spans.push_back(std::move(span));
}

void add_text(std::vector<Span> &spans, std::string_view text, Style const &style) {
  add_span(spans, Span { std::string(text), style.attributes, style.code, style.link, style.style_class });
}

void add_break(std::vector<Span> &spans) {
  spans.push_back(Span { "\n", Attributes::NONE, false, { } });
}

void trim_trailing(std::vector<Span> &spans) {
  while (not spans.empty()) {
    auto &last = spans.back();
    if (last.text == "\n") {
      return;
    }
    while (not last.text.empty() and (last.text.back() == ' ' or last.text.back() == '\t')) {
      last.text.pop_back();
    }
    if (not last.text.empty()) {
      return;
    }
    spans.pop_back();
  }
}

std::shared_ptr<Hyperlink const> make_link(std::string uri) {
  auto link = std::make_shared<Hyperlink>(std::move(uri));
  if (link->is_empty() or is_blank(link->get_uri())) {
    return { };
  }
  return link;
}

std::string plain_text(std::string_view text) {
  return decode_entities(unescape(text));
}

void parse_inline_into(std::string_view text, Style const &style, std::vector<Span> &spans, int depth);

std::vector<Span> parse_inline(std::string_view text, int depth) {
  auto spans = std::vector<Span> { };
  parse_inline_into(text, Style { }, spans, depth);
  return spans;
}

std::size_t skip_code_span(std::string_view text, std::size_t at) {
  auto run = std::size_t(1);
  while (at + run < text.size() and text[at + run] == '`') {
    ++run;
  }
  auto i = at + run;
  while (i < text.size()) {
    if (text[i] == '`') {
      auto other = std::size_t(1);
      while (i + other < text.size() and text[i + other] == '`') {
        ++other;
      }
      if (other == run) {
        return i + other;
      }
      i += other;
    } else {
      ++i;
    }
  }
  return missing;
}

std::size_t find_bracket_end(std::string_view text, std::size_t open) {
  auto depth = 0;
  auto i = open + 1;
  while (i < text.size()) {
    auto c = text[i];
    if (c == '\\' and i + 1 < text.size()) {
      i += 2;
      continue;
    }
    if (c == '`') {
      auto after = skip_code_span(text, i);
      if (after == missing) {
        auto run = std::size_t(1);
        while (i + run < text.size() and text[i + run] == '`') {
          ++run;
        }
        i += run;
      } else {
        i = after;
      }
      continue;
    }
    if (c == '[') {
      ++depth;
    } else if (c == ']') {
      if (depth == 0) {
        return i;
      }
      --depth;
    }
    ++i;
  }
  return missing;
}

bool parse_destination(std::string_view text, std::size_t open, std::string &destination, std::size_t &after) {
  auto const size = text.size();
  auto i = open + 1;
  while (i < size and is_space(text[i])) {
    ++i;
  }
  auto raw = std::string { };
  if (i < size and text[i] == '<') {
    ++i;
    auto start = i;
    while (i < size and text[i] != '>') {
      if (text[i] == '\n' or text[i] == '<') {
        return false;
      }
      ++i;
    }
    if (i >= size) {
      return false;
    }
    raw.assign(text.substr(start, i - start));
    ++i;
  } else {
    auto depth = 0;
    while (i < size) {
      auto c = text[i];
      if (c == '\\' and i + 1 < size) {
        raw += c;
        raw += text[i + 1];
        i += 2;
        continue;
      }
      if (c == '(') {
        ++depth;
        raw += c;
        ++i;
        continue;
      }
      if (c == ')') {
        if (depth == 0) {
          break;
        }
        --depth;
        raw += c;
        ++i;
        continue;
      }
      if (is_space(c)) {
        break;
      }
      raw += c;
      ++i;
    }
  }
  while (i < size and is_space(text[i])) {
    ++i;
  }
  if (i < size and text[i] != ')') {
    auto opener = text[i];
    auto closer = opener == '(' ? ')' : opener;
    if (opener != '"' and opener != '\'' and opener != '(') {
      return false;
    }
    ++i;
    while (i < size and text[i] != closer) {
      if (text[i] == '\\' and i + 1 < size) {
        i += 2;
      } else {
        ++i;
      }
    }
    if (i >= size) {
      return false;
    }
    ++i;
    while (i < size and is_space(text[i])) {
      ++i;
    }
  }
  if (i >= size or text[i] != ')') {
    return false;
  }
  after = i + 1;
  destination = decode_entities(unescape(raw));
  return true;
}

bool parse_image(std::string_view text, std::size_t start, std::string &alt, std::string &source, std::size_t &after) {
  auto open = start + 1;
  auto close = find_bracket_end(text, open);
  if (close == missing or close + 1 >= text.size() or text[close + 1] != '(') {
    return false;
  }
  if (not parse_destination(text, close + 1, source, after)) {
    return false;
  }
  alt.assign(text.substr(open + 1, close - open - 1));
  return true;
}

bool autolink_at(std::string_view text, std::size_t start, std::string &uri, std::size_t &after) {
  auto close = text.find('>', start + 1);
  if (close == missing) {
    return false;
  }
  auto body = text.substr(start + 1, close - start - 1);
  if (body.empty()) {
    return false;
  }
  for (char c : body) {
    if (is_space(c) or c == '<' or static_cast<unsigned char>(c) < 0x20 or static_cast<unsigned char>(c) == 0x7F) {
      return false;
    }
  }
  if (not body.starts_with("http://") and not body.starts_with("https://") and not body.starts_with("mailto:")) {
    return false;
  }
  uri.assign(body);
  after = close + 1;
  return true;
}

std::size_t find_closer(std::string_view text, std::size_t from, char marker, std::size_t length) {
  auto i = from;
  while (i < text.size()) {
    auto c = text[i];
    if (c == '\\' and i + 1 < text.size()) {
      i += 2;
      continue;
    }
    if (c == '`') {
      auto after = skip_code_span(text, i);
      if (after == missing) {
        auto run = std::size_t(1);
        while (i + run < text.size() and text[i + run] == '`') {
          ++run;
        }
        i += run;
      } else {
        i = after;
      }
      continue;
    }
    if (c == '<') {
      auto tag = read_tag(text, i);
      if (tag.kind != TagKind::NONE) {
        i = tag.end;
        continue;
      }
      ++i;
      continue;
    }
    if (c == marker) {
      auto run = std::size_t(1);
      while (i + run < text.size() and text[i + run] == marker) {
        ++run;
      }
      if (run == length) {
        auto before_ok = i > 0 and not is_space(text[i - 1]);
        auto after_ok = marker != '_' or i + length >= text.size() or
                        not is_ascii_alnum(static_cast<unsigned char>(text[i + length]));
        if (before_ok and after_ok) {
          return i;
        }
      }
      i += run;
      continue;
    }
    ++i;
  }
  return missing;
}

void inline_image(Tag const &tag, Style const &style, std::vector<Span> &spans, int depth) {
  auto source = get_attribute(tag.attrs, "src");
  auto alt = get_attribute(tag.attrs, "alt");
  auto link = make_link(std::move(source));
  auto alt_spans = std::vector<Span> { };
  parse_inline_into(alt, style, alt_spans, depth + 1);
  for (auto &span : alt_spans) {
    if (link) {
      span.link = link;
    }
    add_span(spans, std::move(span));
  }
}

void parse_inline_into(std::string_view text, Style const &style, std::vector<Span> &spans, int depth) {
  if (depth > max_depth) {
    auto literal = std::string(text);
    for (auto &c : literal) {
      if (c == '\n') {
        c = ' ';
      }
    }
    add_text(spans, literal, style);
    return;
  }
  auto i = std::size_t(0);
  auto const size = text.size();
  while (i < size) {
    auto c = text[i];
    if (c == '\n') {
      auto spaces = std::size_t(0);
      while (spaces < i and text[i - 1 - spaces] == ' ') {
        ++spaces;
      }
      if (spaces >= 2) {
        trim_trailing(spans);
        add_break(spans);
      } else {
        trim_trailing(spans);
        if (not spans.empty() and spans.back().text != "\n") {
          add_text(spans, " ", style);
        }
      }
      ++i;
      while (i < size and (text[i] == ' ' or text[i] == '\t')) {
        ++i;
      }
      continue;
    }
    if (c == '\\') {
      if (i + 1 < size and text[i + 1] == '\n') {
        add_break(spans);
        i += 2;
        while (i < size and (text[i] == ' ' or text[i] == '\t')) {
          ++i;
        }
        continue;
      }
      if (i + 1 < size and is_ascii_punct(text[i + 1])) {
        add_text(spans, text.substr(i + 1, 1), style);
        i += 2;
        continue;
      }
      add_text(spans, "\\", style);
      ++i;
      continue;
    }
    if (c == '`') {
      auto run = std::size_t(1);
      while (i + run < size and text[i + run] == '`') {
        ++run;
      }
      auto close = missing;
      auto j = i + run;
      while (j < size) {
        if (text[j] == '`') {
          auto other = std::size_t(1);
          while (j + other < size and text[j + other] == '`') {
            ++other;
          }
          if (other == run) {
            close = j;
            break;
          }
          j += other;
        } else {
          ++j;
        }
      }
      if (close == missing) {
        add_text(spans, text.substr(i, run), style);
        i += run;
        continue;
      }
      auto content = std::string(text.substr(i + run, close - (i + run)));
      for (auto &ch : content) {
        if (ch == '\n') {
          ch = ' ';
        }
      }
      if (content.size() >= 2 and content.front() == ' ' and content.back() == ' ' and
          content.find_first_not_of(' ') != missing) {
        content = content.substr(1, content.size() - 2);
      }
      add_text(spans, content, Style { style.attributes, style.link, true, style.style_class });
      i = close + run;
      continue;
    }
    if (c == '!' and i + 1 < size and text[i + 1] == '[') {
      auto alt = std::string { };
      auto source = std::string { };
      std::size_t after = 0;
      if (parse_image(text, i, alt, source, after)) {
        auto link = make_link(std::move(source));
        auto alt_spans = std::vector<Span> { };
        parse_inline_into(alt, style, alt_spans, depth + 1);
        for (auto &span : alt_spans) {
          if (link) {
            span.link = link;
          }
          add_span(spans, std::move(span));
        }
        i = after;
        continue;
      }
    }
    if (c == '[') {
      auto close = find_bracket_end(text, i);
      if (close != missing) {
        auto inner = style;
        auto next = close + 1;
        auto linked = false;
        if (next < size and text[next] == '(') {
          auto destination = std::string { };
          std::size_t after = 0;
          if (parse_destination(text, next, destination, after)) {
            if (auto link = make_link(std::move(destination))) {
              inner.link = link;
            }
            next = after;
            linked = true;
          }
        }
        auto attribute = ClassAttribute { };
        auto attribute_end = next;
        auto has_attributes = next < size and text[next] == '{' and parse_class_attribute(text, next, attribute, attribute_end);
        if (linked or has_attributes) {
          if (has_attributes and not attribute.name.empty()) {
            inner.style_class = std::move(attribute.name);
          }
          parse_inline_into(text.substr(i + 1, close - i - 1), inner, spans, depth + 1);
          i = has_attributes ? attribute_end : next;
          continue;
        }
      }
    }
    if (c == '<') {
      auto uri = std::string { };
      std::size_t after = 0;
      if (autolink_at(text, i, uri, after)) {
        auto link_style = style;
        link_style.link = make_link(uri);
        add_text(spans, uri, link_style);
        i = after;
        continue;
      }
      auto tag = read_tag(text, i);
      if (tag.kind == TagKind::NONE) {
        add_text(spans, "<", style);
        ++i;
        continue;
      }
      if (tag.kind != TagKind::OPEN) {
        i = tag.end;
        continue;
      }
      if (tag.name == "br") {
        add_break(spans);
        i = tag.end;
        continue;
      }
      if (tag.name == "img") {
        inline_image(tag, style, spans, depth);
        i = tag.end;
        continue;
      }
      if (tag.name == "script" or tag.name == "style") {
        auto close = find_matching_close(text, tag.end, tag.name);
        i = close.found ? close.after : size;
        continue;
      }
      auto container = tag.name == "b" or tag.name == "strong" or tag.name == "i" or tag.name == "em" or
                       tag.name == "code" or tag.name == "del" or tag.name == "s" or tag.name == "strike" or
                       tag.name == "sub" or tag.name == "sup" or tag.name == "a" or tag.name == "span";
      if (container and not tag.self_closing) {
        auto close = find_matching_close(text, tag.end, tag.name);
        if (close.found) {
          auto inner = text.substr(tag.end, close.content_end - tag.end);
          auto inner_style = style;
          if (tag.name == "b" or tag.name == "strong") {
            inner_style.attributes |= Attribute::BOLD;
          } else if (tag.name == "i" or tag.name == "em") {
            inner_style.attributes |= Attribute::ITALIC;
          } else if (tag.name == "del" or tag.name == "s" or tag.name == "strike") {
            inner_style.attributes |= Attribute::CROSSED_OUT;
          } else if (tag.name == "a") {
            auto href = get_attribute(tag.attrs, "href");
            if (auto link = make_link(std::move(href))) {
              inner_style.link = link;
            }
          }
          auto class_name = first_class(get_attribute(tag.attrs, "class"));
          if (not class_name.empty()) {
            inner_style.style_class = std::move(class_name);
          }
          if (tag.name == "code") {
            auto content = decode_entities(inner);
            for (auto &ch : content) {
              if (ch == '\n') {
                ch = ' ';
              }
            }
            add_text(spans, content, Style { inner_style.attributes, inner_style.link, true, inner_style.style_class });
          } else {
            parse_inline_into(inner, inner_style, spans, depth + 1);
          }
          i = close.after;
          continue;
        }
        // An unclosed container tag stays literal, with its content as text.
        add_text(spans, text.substr(i, tag.end - i), style);
        i = tag.end;
        continue;
      }
      i = tag.end;
      continue;
    }
    if (c == '&') {
      auto decoded = std::string { };
      std::size_t after = 0;
      if (decode_entity_at(text, i, decoded, after)) {
        add_text(spans, decoded, style);
        i = after;
      } else {
        add_text(spans, "&", style);
        ++i;
      }
      continue;
    }
    if (c == '~' and i + 1 < size and text[i + 1] == '~') {
      if (i + 2 < size and not is_space(text[i + 2])) {
        auto close = find_closer(text, i + 2, '~', 2);
        if (close != missing) {
          auto inner = style;
          inner.attributes |= Attribute::CROSSED_OUT;
          parse_inline_into(text.substr(i + 2, close - (i + 2)), inner, spans, depth + 1);
          i = close + 2;
          continue;
        }
      }
      add_text(spans, "~~", style);
      i += 2;
      continue;
    }
    if (c == '*' or c == '_') {
      auto run = std::size_t(1);
      while (i + run < size and text[i + run] == c) {
        ++run;
      }
      auto use = run >= 3 ? std::size_t(3) : run;
      auto can_open = i + use < size and not is_space(text[i + use]);
      if (c == '_') {
        can_open = can_open and (i == 0 or not is_ascii_alnum(static_cast<unsigned char>(text[i - 1])));
      }
      if (can_open) {
        auto close = find_closer(text, i + use, c, use);
        if (close != missing) {
          auto inner = style;
          if (use >= 3) {
            inner.attributes |= (Attribute::BOLD | Attribute::ITALIC);
          } else if (use == 2) {
            inner.attributes |= Attribute::BOLD;
          } else {
            inner.attributes |= Attribute::ITALIC;
          }
          parse_inline_into(text.substr(i + use, close - (i + use)), inner, spans, depth + 1);
          i = close + use;
          continue;
        }
      }
      add_text(spans, text.substr(i, run), style);
      i += run;
      continue;
    }
    if (c == '\t') {
      add_text(spans, " ", style);
      ++i;
      continue;
    }
    add_text(spans, text.substr(i, 1), style);
    ++i;
  }
}

// ---- line blocks ----------------------------------------------------------

struct Heading {
  bool ok = false;
  int level = 0;
  std::string_view text;
};

Heading atx_heading(std::string_view line) {
  auto text = trim_left(line);
  auto hashes = std::size_t(0);
  while (hashes < text.size() and text[hashes] == '#') {
    ++hashes;
  }
  if (hashes == 0 or hashes > 6) {
    return { };
  }
  if (hashes < text.size() and text[hashes] != ' ' and text[hashes] != '\t') {
    return { };
  }
  auto content = trim(text.substr(hashes));
  if (not content.empty() and content.back() == '#') {
    auto start = content.size();
    while (start > 0 and content[start - 1] == '#') {
      --start;
    }
    if (start == 0) {
      content = { };
    } else if (content[start - 1] == ' ' or content[start - 1] == '\t') {
      content = trim_right(content.substr(0, start));
    }
  }
  return { true, int(hashes), content };
}

bool is_thematic_break(std::string_view line) {
  auto text = trim_left(line);
  if (text.empty()) {
    return false;
  }
  auto marker = text.front();
  if (marker != '-' and marker != '*' and marker != '_') {
    return false;
  }
  auto count = 0;
  for (char c : text) {
    if (c == marker) {
      ++count;
    } else if (c != ' ' and c != '\t') {
      return false;
    }
  }
  return count >= 3;
}

struct Fence {
  bool ok = false;
  char marker = 0;
  std::size_t length = 0;
  std::string info;
  std::size_t indent = 0;
};

Fence fence_open(std::string_view line) {
  auto indent = leading_spaces(line);
  if (indent > 3) {
    return { };
  }
  auto text = line.substr(indent);
  if (text.empty()) {
    return { };
  }
  auto marker = text.front();
  if (marker != '`' and marker != '~') {
    return { };
  }
  auto run = std::size_t(0);
  while (run < text.size() and text[run] == marker) {
    ++run;
  }
  if (run < 3) {
    return { };
  }
  auto rest = text.substr(run);
  if (marker == '`' and rest.find('`') != missing) {
    return { };
  }
  auto fence = Fence { true, marker, run, std::string(trim(rest)), indent };
  return fence;
}

bool fence_close(std::string_view line, Fence const &fence) {
  auto indent = leading_spaces(line);
  if (indent > 3) {
    return false;
  }
  auto text = line.substr(indent);
  auto run = std::size_t(0);
  while (run < text.size() and text[run] == fence.marker) {
    ++run;
  }
  if (run < fence.length) {
    return false;
  }
  for (auto i = run; i < text.size(); ++i) {
    if (text[i] != ' ' and text[i] != '\t') {
      return false;
    }
  }
  return true;
}

bool quote_prefix(std::string_view line, std::string &content) {
  auto indent = leading_spaces(line);
  if (indent > 3 or indent >= line.size() or line[indent] != '>') {
    return false;
  }
  auto rest = line.substr(indent + 1);
  if (not rest.empty() and (rest.front() == ' ' or rest.front() == '\t')) {
    rest.remove_prefix(1);
  }
  content.assign(rest);
  return true;
}

struct FencedDiv {
  bool ok = false;
  std::size_t length = 0;
  std::size_t indent = 0;
  std::string class_name;
};

// A fenced div opens with three or more colons and a non-empty info string
// (`::: owner` or `::: {.owner}`). A bare `:::` only closes.
FencedDiv fenced_div_open(std::string_view line) {
  auto indent = leading_spaces(line);
  if (indent > 3) {
    return { };
  }
  auto text = line.substr(indent);
  auto run = std::size_t(0);
  while (run < text.size() and text[run] == ':') {
    ++run;
  }
  if (run < 3) {
    return { };
  }
  auto info = trim(text.substr(run));
  if (info.empty()) {
    return { };
  }
  auto div = FencedDiv { true, run, indent, { } };
  if (info.front() == '{') {
    auto attribute = ClassAttribute { };
    auto after = std::size_t(0);
    if (parse_class_attribute(info, 0, attribute, after) and after == info.size()) {
      div.class_name = std::move(attribute.name);
    }
  } else if (is_class_name(info)) {
    div.class_name = std::string(info);
  }
  return div;
}

bool fenced_div_close(std::string_view line, FencedDiv const &div) {
  auto indent = leading_spaces(line);
  if (indent > 3) {
    return false;
  }
  auto text = line.substr(indent);
  auto run = std::size_t(0);
  while (run < text.size() and text[run] == ':') {
    ++run;
  }
  if (run < div.length) {
    return false;
  }
  for (auto i = run; i < text.size(); ++i) {
    if (text[i] != ' ' and text[i] != '\t' and text[i] != '\r') {
      return false;
    }
  }
  return true;
}

// The five GitHub callout kinds. A closed set keeps `[!FOO]` literal text
// rather than silently turning every bracketed marker into a callout.
bool callout_kind(std::string_view line, std::string &kind) {
  auto text = trim(line);
  if (text.size() < 5 or not text.starts_with("[!") or text.back() != ']') {
    return false;
  }
  auto name = uppercase(text.substr(2, text.size() - 3));
  if (name != "NOTE" and name != "TIP" and name != "IMPORTANT" and name != "WARNING" and name != "CAUTION") {
    return false;
  }
  kind = std::move(name);
  return true;
}

struct ListMarker {
  bool ok = false;
  bool ordered = false;
  int number = 1;
  char marker = 0;
  std::string_view content;
  std::size_t content_indent = 0;
};

ListMarker list_marker(std::string_view line) {
  auto indent = leading_spaces(line);
  if (indent > 3) {
    return { };
  }
  auto text = line.substr(indent);
  if (text.empty()) {
    return { };
  }
  auto width = std::size_t(0);
  auto ordered = false;
  auto number = 1;
  auto marker = char(0);
  auto first = text.front();
  if (first == '-' or first == '*' or first == '+') {
    width = 1;
    marker = first;
  } else if (first >= '0' and first <= '9') {
    auto i = std::size_t(0);
    auto value = 0;
    while (i < text.size() and text[i] >= '0' and text[i] <= '9' and i < 9) {
      value = value * 10 + (text[i] - '0');
      ++i;
    }
    if (i >= text.size() or (text[i] != '.' and text[i] != ')')) {
      return { };
    }
    marker = text[i];
    width = i + 1;
    ordered = true;
    number = value;
  } else {
    return { };
  }
  if (width < text.size() and text[width] != ' ' and text[width] != '\t') {
    return { };
  }
  auto after = width;
  while (after < text.size() and (text[after] == ' ' or text[after] == '\t')) {
    ++after;
  }
  auto spaces = after - width;
  auto padding = spaces == 0 ? std::size_t(1) : (spaces > 4 ? std::size_t(1) : spaces);
  auto content_start = width + (spaces == 0 ? std::size_t(0) : padding);
  if (content_start > text.size()) {
    content_start = text.size();
  }
  return { true, ordered, number, marker, text.substr(content_start), indent + width + padding };
}

bool split_table_cells(std::string_view line, std::vector<std::string> &cells) {
  auto text = trim(line);
  if (text.empty()) {
    return false;
  }
  if (text.find('|') == missing) {
    cells.emplace_back(text);
    return true;
  }
  if (text.front() == '|') {
    text.remove_prefix(1);
  }
  if (not text.empty() and text.back() == '|' and (text.size() < 2 or text[text.size() - 2] != '\\')) {
    text.remove_suffix(1);
  }
  auto cell = std::string { };
  for (auto i = std::size_t(0); i < text.size(); ++i) {
    if (text[i] == '\\' and i + 1 < text.size()) {
      cell += text[i];
      cell += text[i + 1];
      ++i;
      continue;
    }
    if (text[i] == '|') {
      cells.push_back(std::string(trim(cell)));
      cell.clear();
      continue;
    }
    cell += text[i];
  }
  cells.push_back(std::string(trim(cell)));
  return true;
}

bool delimiter_row(std::string_view line, std::vector<Alignment> &alignments) {
  auto cells = std::vector<std::string> { };
  if (not split_table_cells(line, cells) or cells.empty()) {
    return false;
  }
  for (auto &raw : cells) {
    auto cell = trim(raw);
    if (cell.empty()) {
      return false;
    }
    auto left = cell.front() == ':';
    auto right = cell.back() == ':';
    if (left) {
      cell.remove_prefix(1);
    }
    if (right and not cell.empty()) {
      cell.remove_suffix(1);
    }
    if (cell.empty()) {
      return false;
    }
    for (char c : cell) {
      if (c != '-') {
        return false;
      }
    }
    alignments.push_back(left and right ? Alignment::CENTER : right ? Alignment::RIGHT : Alignment::LEFT);
  }
  return true;
}

bool is_table_start(std::vector<std::string> const &lines, std::size_t i) {
  if (i + 1 >= lines.size()) {
    return false;
  }
  if (std::string_view(lines[i]).find('|') == missing and std::string_view(lines[i + 1]).find('|') == missing) {
    return false;
  }
  auto header = std::vector<std::string> { };
  if (not split_table_cells(lines[i], header) or header.empty()) {
    return false;
  }
  auto alignments = std::vector<Alignment> { };
  if (not delimiter_row(lines[i + 1], alignments)) {
    return false;
  }
  return alignments.size() == header.size();
}

bool is_block_html_start(std::string_view line) {
  auto text = trim_left(line);
  if (text.empty() or text.front() != '<') {
    return false;
  }
  if (text.starts_with("<!--")) {
    return true;
  }
  auto tag = read_tag(text, 0);
  return tag.kind == TagKind::OPEN and (is_block_tag(tag.name) or tag.name == "script" or tag.name == "style");
}

bool starts_block(std::vector<std::string> const &lines, std::size_t i) {
  auto line = std::string_view(lines[i]);
  std::string ignored;
  return is_thematic_break(line) or fence_open(line).ok or fenced_div_open(line).ok or atx_heading(line).ok or
         quote_prefix(line, ignored) or is_block_html_start(line) or list_marker(line).ok;
}

Block parse_table(std::vector<std::string> const &lines, std::size_t &i, int depth) {
  auto block = Block { };
  block.kind = Block::Kind::TABLE;
  auto header_cells = std::vector<std::string> { };
  split_table_cells(lines[i], header_cells);
  delimiter_row(lines[i + 1], block.table.alignments);
  auto columns = block.table.alignments.size();
  block.table.header.resize(columns);
  for (auto c = std::size_t(0); c < columns and c < header_cells.size(); ++c) {
    auto cell = trim(std::string_view(header_cells[c]));
    if (not cell.empty()) {
      block.table.header[c] = parse_inline(cell, depth + 1);
    }
  }
  i += 2;
  while (i < lines.size() and not is_blank(lines[i])) {
    if (starts_block(lines, i)) {
      break;
    }
    auto cells = std::vector<std::string> { };
    split_table_cells(lines[i], cells);
    auto row = std::vector<std::vector<Span>>(columns);
    for (auto c = std::size_t(0); c < columns and c < cells.size(); ++c) {
      auto cell = trim(std::string_view(cells[c]));
      if (not cell.empty()) {
        row[c] = parse_inline(cell, depth + 1);
      }
    }
    block.table.rows.push_back(std::move(row));
    ++i;
  }
  return block;
}

std::size_t collect_html(std::vector<std::string> const &lines, std::size_t start, std::string &fragment, bool *closed = nullptr) {
  if (closed) {
    *closed = true;
  }
  auto first = std::string_view(lines[start]);
  auto text = trim_left(first);
  auto offset = first.size() - text.size();
  auto comment = text.starts_with("<!--");
  auto persistent = comment;
  auto structural = false;
  auto name = std::string { };
  auto open_end = std::size_t(0);
  if (not comment) {
    auto tag = read_tag(text, 0);
    if (tag.kind != TagKind::OPEN) {
      fragment = std::string(first);
      return 1;
    }
    if (is_void_tag(tag.name) or tag.self_closing) {
      fragment = std::string(first);
      return 1;
    }
    name = tag.name;
    open_end = offset + tag.end;
    persistent = name == "script" or name == "style" or name == "pre";
    structural = name == "div" or name == "details" or name == "blockquote" or name == "ul" or name == "ol" or
                 name == "li" or name == "table" or name == "thead" or name == "tbody" or name == "tr";
  }
  if (comment or persistent or structural) {
    // A container may hold blank lines (a div's paragraphs, a list's items,
    // a table's rows), so scan for its close before falling back to a blank
    // line when the tag is unclosed.
    auto joined = std::string { };
    auto consumed = std::size_t(0);
    auto found = false;
    for (auto last = start; last < lines.size(); ++last) {
      if (last > start) {
        joined += '\n';
      }
      joined += lines[last];
      ++consumed;
      if (comment) {
        if (joined.find("-->") != missing) {
          found = true;
          break;
        }
      } else if (find_matching_close(joined, open_end, name).found) {
        found = true;
        break;
      }
    }
    if (found or comment or persistent) {
      fragment = std::move(joined);
      return consumed == 0 ? 1 : consumed;
    }
    if (structural and closed) {
      *closed = false;
    }
    joined.clear();
    consumed = 0;
    for (auto last = start; last < lines.size(); ++last) {
      if (last > start) {
        if (is_blank(lines[last])) {
          break;
        }
        joined += '\n';
      }
      joined += lines[last];
      ++consumed;
    }
    fragment = std::move(joined);
    return consumed == 0 ? 1 : consumed;
  }
  auto joined = std::string { };
  auto consumed = std::size_t(0);
  for (auto last = start; last < lines.size(); ++last) {
    if (last > start) {
      if (is_blank(lines[last])) {
        break;
      }
      joined += '\n';
    }
    joined += lines[last];
    ++consumed;
  }
  fragment = std::move(joined);
  return consumed == 0 ? 1 : consumed;
}

// ---- block parsing --------------------------------------------------------

using LineSpan = std::pair<std::size_t, std::size_t>;

std::vector<Block> parse_blocks(std::vector<std::string> const &lines, int depth, std::size_t *last_block_start = nullptr, std::vector<LineSpan> *block_spans = nullptr);

std::vector<Block> parse_html_blocks(std::string_view html, int depth);

void append_blocks(std::vector<Block> &target, std::vector<Block> &&source) {
  for (auto &block : source) {
    target.push_back(std::move(block));
  }
}

std::vector<std::string> pre_lines(std::string_view inner) {
  if (not inner.empty() and inner.front() == '\n') {
    inner.remove_prefix(1);
  }
  if (not inner.empty() and inner.back() == '\n') {
    inner.remove_suffix(1);
  }
  auto text = trim_left(inner);
  auto offset = inner.size() - text.size();
  auto tag = read_tag(text, 0);
  if (tag.kind == TagKind::OPEN and tag.name == "code") {
    auto close = find_matching_close(inner, offset + tag.end, "code");
    if (close.found) {
      inner = inner.substr(offset + tag.end, close.content_end - (offset + tag.end));
    }
  }
  auto decoded = decode_entities(inner);
  auto lines = std::vector<std::string> { };
  auto start = std::size_t(0);
  while (start <= decoded.size()) {
    auto end = decoded.find('\n', start);
    if (end == missing) {
      auto line = std::string(decoded.substr(start));
      if (not line.empty() and line.back() == '\r') {
        line.pop_back();
      }
      lines.push_back(std::move(line));
      break;
    }
    auto line = std::string(decoded.substr(start, end - start));
    if (not line.empty() and line.back() == '\r') {
      line.pop_back();
    }
    lines.push_back(std::move(line));
    start = end + 1;
    if (start == decoded.size()) {
      break;
    }
  }
  if (lines.size() == 1 and lines.front().empty()) {
    lines.clear();
  }
  return lines;
}

Block html_item(std::string_view inner, int depth) {
  auto item = Block { };
  item.kind = Block::Kind::ITEM;
  auto blocks = parse_html_blocks(inner, depth + 1);
  for (auto it = blocks.begin(); it != blocks.end(); ++it) {
    if (it->kind == Block::Kind::PARAGRAPH) {
      item.spans = std::move(it->spans);
      blocks.erase(it);
      break;
    }
  }
  item.children = std::move(blocks);
  return item;
}

bool parse_html_list(std::string_view inner, bool ordered, int depth, Block &out) {
  auto list = Block { };
  list.kind = Block::Kind::LIST;
  list.ordered = ordered;
  list.start = 1;
  auto i = std::size_t(0);
  auto found = false;
  while (i < inner.size()) {
    auto lt = inner.find('<', i);
    if (lt == missing) {
      break;
    }
    auto tag = read_tag(inner, lt);
    if (tag.kind == TagKind::NONE) {
      i = lt + 1;
      continue;
    }
    if (tag.kind == TagKind::OPEN and tag.name == "li") {
      auto close = find_matching_close(inner, tag.end, "li");
      auto content = std::string_view { };
      auto after = inner.size();
      if (close.found) {
        content = inner.substr(tag.end, close.content_end - tag.end);
        after = close.after;
      } else {
        auto next = find_next_open(inner, tag.end, "li");
        if (next == missing) {
          content = inner.substr(tag.end);
        } else {
          content = inner.substr(tag.end, next - tag.end);
          after = next;
        }
      }
      list.children.push_back(html_item(content, depth));
      found = true;
      i = after;
      continue;
    }
    i = tag.end;
  }
  if (not found) {
    return false;
  }
  out = std::move(list);
  return true;
}

struct HtmlCell {
  bool header = false;
  std::string text;
};

std::vector<HtmlCell> parse_html_row(std::string_view row) {
  auto cells = std::vector<HtmlCell> { };
  auto i = std::size_t(0);
  while (i < row.size()) {
    auto lt = row.find('<', i);
    if (lt == missing) {
      break;
    }
    auto tag = read_tag(row, lt);
    if (tag.kind == TagKind::NONE) {
      i = lt + 1;
      continue;
    }
    if (tag.kind == TagKind::OPEN and (tag.name == "td" or tag.name == "th")) {
      auto close = find_matching_close(row, tag.end, tag.name);
      auto content = close.found ? row.substr(tag.end, close.content_end - tag.end) : row.substr(tag.end);
      cells.push_back({ tag.name == "th", std::string(content) });
      i = close.found ? close.after : row.size();
      continue;
    }
    i = tag.end;
  }
  return cells;
}

bool parse_html_table(std::string_view inner, Table &table) {
  auto rows = std::vector<std::vector<HtmlCell>> { };
  auto i = std::size_t(0);
  while (i < inner.size()) {
    auto lt = inner.find('<', i);
    if (lt == missing) {
      break;
    }
    auto tag = read_tag(inner, lt);
    if (tag.kind == TagKind::NONE) {
      i = lt + 1;
      continue;
    }
    if (tag.kind == TagKind::OPEN and tag.name == "tr") {
      auto close = find_matching_close(inner, tag.end, "tr");
      auto content = close.found ? inner.substr(tag.end, close.content_end - tag.end) : inner.substr(tag.end);
      auto row = parse_html_row(content);
      if (not row.empty()) {
        rows.push_back(std::move(row));
      }
      i = close.found ? close.after : inner.size();
      continue;
    }
    i = tag.end;
  }
  if (rows.empty()) {
    auto row = parse_html_row(inner);
    if (not row.empty()) {
      rows.push_back(std::move(row));
    }
  }
  if (rows.empty()) {
    return false;
  }
  auto header_row = missing;
  for (auto r = std::size_t(0); r < rows.size() and header_row == missing; ++r) {
    for (auto const &cell : rows[r]) {
      if (cell.header) {
        header_row = r;
        break;
      }
    }
  }
  if (header_row == missing) {
    header_row = 0;
  }
  auto columns = rows[header_row].size();
  table.alignments.assign(columns, Alignment::LEFT);
  table.header.resize(columns);
  for (auto c = std::size_t(0); c < columns; ++c) {
    auto cell = trim(std::string_view(rows[header_row][c].text));
    if (not cell.empty()) {
      table.header[c] = parse_inline(cell, 0);
    }
  }
  for (auto r = std::size_t(0); r < rows.size(); ++r) {
    if (r == header_row) {
      continue;
    }
    auto row = std::vector<std::vector<Span>>(columns);
    for (auto c = std::size_t(0); c < columns and c < rows[r].size(); ++c) {
      auto cell = trim(std::string_view(rows[r][c].text));
      if (not cell.empty()) {
        row[c] = parse_inline(cell, 0);
      }
    }
    table.rows.push_back(std::move(row));
  }
  return true;
}

void handle_html_block(Tag const &tag, std::string_view inner, int depth, std::vector<Block> &blocks) {
  auto const &name = tag.name;
  auto class_name = first_class(get_attribute(tag.attrs, "class"));
  if (name == "p") {
    auto spans = parse_inline(trim(inner), depth + 1);
    if (not spans.empty()) {
      auto block = Block { };
      block.kind = Block::Kind::PARAGRAPH;
      block.spans = std::move(spans);
      block.style_class = std::move(class_name);
      blocks.push_back(std::move(block));
    }
  } else if (name.size() == 2 and name[0] == 'h' and name[1] >= '1' and name[1] <= '6') {
    auto block = Block { };
    block.kind = Block::Kind::HEADING;
    block.level = name[1] - '0';
    block.spans = parse_inline(trim(inner), depth + 1);
    block.style_class = std::move(class_name);
    blocks.push_back(std::move(block));
  } else if (name == "div") {
    if (class_name.empty()) {
      append_blocks(blocks, parse_html_blocks(inner, depth + 1));
    } else {
      auto block = Block { };
      block.kind = Block::Kind::DIV;
      block.style_class = std::move(class_name);
      block.children = parse_html_blocks(inner, depth + 1);
      blocks.push_back(std::move(block));
    }
  } else if (name == "details") {
    auto block = Block { };
    block.kind = Block::Kind::DETAILS;
    block.style_class = std::move(class_name);
    block.open = has_attribute(tag.attrs, "open");
    auto body = std::string(inner);
    auto summary_at = find_next_open(inner, 0, "summary");
    auto leading = inner.size() - trim_left(inner).size();
    if (summary_at == leading) {
      auto summary_tag = read_tag(inner, summary_at);
      auto close = find_matching_close(inner, summary_tag.end, "summary");
      if (close.found) {
        block.spans = parse_inline(trim(inner.substr(summary_tag.end, close.content_end - summary_tag.end)), depth + 1);
        body.assign(inner.substr(0, summary_at));
        body += '\n';
        body += inner.substr(close.after);
      }
    }
    block.children = parse_blocks(split_lines(body), depth + 1);
    blocks.push_back(std::move(block));
  } else if (name == "blockquote") {
    auto block = Block { };
    block.kind = Block::Kind::QUOTE;
    block.style_class = std::move(class_name);
    block.children = parse_html_blocks(inner, depth + 1);
    blocks.push_back(std::move(block));
  } else if (name == "pre") {
    auto block = Block { };
    block.kind = Block::Kind::CODE;
    block.code_lines = pre_lines(inner);
    blocks.push_back(std::move(block));
  } else if (name == "hr") {
    auto block = Block { };
    block.kind = Block::Kind::RULE;
    blocks.push_back(std::move(block));
  } else if (name == "ul" or name == "ol") {
    auto list = Block { };
    if (parse_html_list(inner, name == "ol", depth, list)) {
      blocks.push_back(std::move(list));
    } else {
      append_blocks(blocks, parse_html_blocks(inner, depth + 1));
    }
  } else if (name == "table") {
    auto table = Table { };
    if (parse_html_table(inner, table)) {
      auto block = Block { };
      block.kind = Block::Kind::TABLE;
      block.table = std::move(table);
      blocks.push_back(std::move(block));
    } else {
      append_blocks(blocks, parse_html_blocks(inner, depth + 1));
    }
  } else if (name == "li") {
    blocks.push_back(html_item(inner, depth));
  } else {
    append_blocks(blocks, parse_html_blocks(inner, depth + 1));
  }
}

std::vector<Block> parse_html_blocks(std::string_view html, int depth) {
  auto blocks = std::vector<Block> { };
  if (depth > max_depth) {
    auto text = trim(html);
    if (not text.empty()) {
      auto block = Block { };
      block.kind = Block::Kind::PARAGRAPH;
      block.spans = parse_inline(text, depth);
      blocks.push_back(std::move(block));
    }
    return blocks;
  }
  auto text = std::string { };
  auto flush = [&] {
    auto lines = split_lines(text);
    auto chunk = std::vector<std::string> { };
    auto emit = [&] {
      auto joined = join_lines(chunk);
      chunk.clear();
      auto content = trim_right(joined);
      if (content.empty()) {
        return;
      }
      auto spans = parse_inline(content, depth + 1);
      if (not spans.empty()) {
        auto block = Block { };
        block.kind = Block::Kind::PARAGRAPH;
        block.spans = std::move(spans);
        blocks.push_back(std::move(block));
      }
    };
    for (auto const &line : lines) {
      if (is_blank(line)) {
        emit();
      } else {
        chunk.emplace_back(trim_left(line));
      }
    }
    emit();
    text.clear();
  };
  auto i = std::size_t(0);
  while (i < html.size()) {
    if (html[i] != '<') {
      text += html[i++];
      continue;
    }
    auto tag = read_tag(html, i);
    if (tag.kind == TagKind::NONE) {
      text += '<';
      ++i;
      continue;
    }
    if (tag.kind == TagKind::COMMENT) {
      i = tag.end;
      continue;
    }
    if (tag.kind == TagKind::OPEN) {
      if (tag.name == "script" or tag.name == "style") {
        auto close = find_matching_close(html, tag.end, tag.name);
        i = close.found ? close.after : html.size();
        continue;
      }
      if (is_block_tag(tag.name)) {
        flush();
        if (is_void_tag(tag.name)) {
          handle_html_block(tag, { }, depth, blocks);
          i = tag.end;
          continue;
        }
        auto close = find_matching_close(html, tag.end, tag.name);
        auto inner = close.found ? html.substr(tag.end, close.content_end - tag.end) : html.substr(tag.end);
        handle_html_block(tag, inner, depth, blocks);
        i = close.found ? close.after : html.size();
        continue;
      }
    }
    text.append(html.substr(i, tag.end - i));
    i = tag.end;
  }
  flush();
  return blocks;
}

Block parse_list(std::vector<std::string> const &lines, std::size_t &i, int depth) {
  auto list = Block { };
  list.kind = Block::Kind::LIST;
  auto first = list_marker(lines[i]);
  list.ordered = first.ordered;
  list.start = first.ordered ? first.number : 1;
  auto const ordered = first.ordered;
  auto const marker_char = first.marker;

  while (i < lines.size()) {
    auto marker = list_marker(lines[i]);
    if (not marker.ok or marker.ordered != ordered or marker.marker != marker_char) {
      break;
    }
    auto item = Block { };
    item.kind = Block::Kind::ITEM;
    auto content = marker.content;
    if (content.size() >= 3 and content[0] == '[' and content[2] == ']' and
        (content[1] == ' ' or content[1] == 'x' or content[1] == 'X') and
        (content.size() == 3 or content[3] == ' ' or content[3] == '\t')) {
      item.task = true;
      item.checked = content[1] != ' ';
      content.remove_prefix(3);
      if (not content.empty() and (content.front() == ' ' or content.front() == '\t')) {
        content.remove_prefix(1);
      }
    }
    auto item_lines = std::vector<std::string> { };
    item_lines.emplace_back(content);
    ++i;
    while (i < lines.size()) {
      if (is_blank(lines[i])) {
        item_lines.emplace_back();
        ++i;
        continue;
      }
      auto indent = leading_spaces(lines[i]);
      if (indent >= marker.content_indent) {
        item_lines.emplace_back(std::string_view(lines[i]).substr(marker.content_indent));
        ++i;
        continue;
      }
      break;
    }
    auto blocks = parse_blocks(item_lines, depth + 1);
    for (auto it = blocks.begin(); it != blocks.end(); ++it) {
      if (it->kind == Block::Kind::PARAGRAPH) {
        item.spans = std::move(it->spans);
        blocks.erase(it);
        break;
      }
    }
    item.children = std::move(blocks);
    list.children.push_back(std::move(item));
  }
  return list;
}

bool standalone_image(std::string_view text, std::string &path, std::string &alt) {
  auto content = trim(text);
  if (content.empty()) {
    return false;
  }
  if (content.size() >= 2 and content[0] == '!' and content[1] == '[') {
    auto alt_text = std::string { };
    auto source = std::string { };
    auto after = std::size_t(0);
    if (not parse_image(content, 0, alt_text, source, after) or after != content.size()) {
      return false;
    }
    alt = plain_text(alt_text);
    path = std::move(source);
    return true;
  }
  if (content.front() == '<') {
    auto tag = read_tag(content, 0);
    if (tag.kind == TagKind::OPEN and tag.name == "img" and tag.end == content.size()) {
      path = get_attribute(tag.attrs, "src");
      alt = get_attribute(tag.attrs, "alt");
      return true;
    }
  }
  return false;
}

std::vector<Block> parse_blocks(std::vector<std::string> const &lines, int depth, std::size_t *last_block_start, std::vector<LineSpan> *block_spans) {
  auto blocks = std::vector<Block> { };
  auto i = std::size_t(0);
  // At depth zero the caller needs the source line of the last emitted block:
  // a streamed parser re-parses from there when more lines extend it.
  auto emit = [&](Block block, std::size_t start, std::size_t end) {
    if (depth == 0) {
      if (last_block_start) {
        *last_block_start = start;
      }
      if (block_spans) {
        block_spans->emplace_back(start, end);
      }
    }
    blocks.push_back(std::move(block));
  };
  while (i < lines.size()) {
    auto line = std::string_view(lines[i]);
    if (is_blank(line)) {
      ++i;
      continue;
    }
    auto const block_start = i;
    if (depth < max_depth) {
      if (is_thematic_break(line)) {
        auto block = Block { };
        block.kind = Block::Kind::RULE;
        ++i;
        emit(std::move(block), block_start, i);
        continue;
      }
      if (auto fence = fence_open(line); fence.ok) {
        auto block = Block { };
        block.kind = Block::Kind::CODE;
        block.info = std::move(fence.info);
        ++i;
        while (i < lines.size() and not fence_close(lines[i], fence)) {
          auto code_line = std::string_view(lines[i]);
          auto drop = std::min(leading_spaces(code_line), fence.indent);
          block.code_lines.emplace_back(code_line.substr(drop));
          ++i;
        }
        if (i < lines.size()) {
          ++i;
        }
        emit(std::move(block), block_start, i);
        continue;
      }
      if (auto div = fenced_div_open(line); div.ok) {
        auto block = Block { };
        block.kind = Block::Kind::DIV;
        block.style_class = std::move(div.class_name);
        auto inner = std::vector<std::string> { };
        ++i;
        while (i < lines.size() and not fenced_div_close(lines[i], div)) {
          auto inner_line = std::string_view(lines[i]);
          auto drop = std::min(leading_spaces(inner_line), div.indent);
          inner.emplace_back(inner_line.substr(drop));
          ++i;
        }
        if (i < lines.size()) {
          ++i;
        }
        block.children = parse_blocks(inner, depth + 1);
        emit(std::move(block), block_start, i);
        continue;
      }
      if (auto heading = atx_heading(line); heading.ok) {
        auto block = Block { };
        block.kind = Block::Kind::HEADING;
        block.level = heading.level;
        block.spans = parse_inline(heading.text, depth + 1);
        ++i;
        emit(std::move(block), block_start, i);
        continue;
      }
      std::string quoted;
      if (quote_prefix(line, quoted)) {
        auto inner = std::vector<std::string> { };
        auto j = i;
        while (j < lines.size()) {
          std::string content;
          if (not quote_prefix(lines[j], content)) {
            break;
          }
          inner.push_back(std::move(content));
          ++j;
        }
        auto block = Block { };
        block.kind = Block::Kind::QUOTE;
        if (not inner.empty() and callout_kind(inner.front(), block.callout)) {
          inner.erase(inner.begin());
        }
        block.children = parse_blocks(inner, depth + 1);
        i = j;
        emit(std::move(block), block_start, i);
        continue;
      }
      if (is_block_html_start(line)) {
        auto fragment = std::string { };
        auto closed = true;
        auto consumed = collect_html(lines, i, fragment, &closed);
        // A fragment can produce no block at all (an empty <div>); only then
        // does the last emitted block stay the real checkpoint.
        auto const before = blocks.size();
        append_blocks(blocks, parse_html_blocks(fragment, depth + 1));
        i += consumed;
        if (blocks.size() != before) {
          if (depth == 0) {
            if (last_block_start) {
              *last_block_start = block_start;
            }
            if (block_spans) {
              for (auto emitted = before; emitted < blocks.size(); ++emitted) {
                block_spans->emplace_back(block_start, i);
              }
            }
          }
        }
        // While streaming, an unclosed structural HTML block may still gain
        // its closing tag and more lines, so keep it and the lines after it in
        // the re-parsed tail instead of committing the block as final.
        if (not closed and last_block_start and blocks.size() != before) {
          break;
        }
        continue;
      }
      if (list_marker(line).ok) {
        auto block = parse_list(lines, i, depth);
        emit(std::move(block), block_start, i);
        continue;
      }
      if (is_table_start(lines, i)) {
        auto block = parse_table(lines, i, depth);
        emit(std::move(block), block_start, i);
        continue;
      }
    }

    auto paragraph = std::vector<std::string> { };
    while (i < lines.size() and not is_blank(lines[i])) {
      if (not paragraph.empty() and depth < max_depth) {
        if (starts_block(lines, i) or is_table_start(lines, i)) {
          break;
        }
      }
      paragraph.emplace_back(trim_left(lines[i]));
      ++i;
    }
    auto joined = join_lines(paragraph);
    auto path = std::string { };
    auto alt = std::string { };
    if (standalone_image(joined, path, alt)) {
      auto block = Block { };
      block.kind = Block::Kind::IMAGE;
      block.image_path = std::move(path);
      block.image_alt = std::move(alt);
      block.image_link = make_link(block.image_path);
      emit(std::move(block), block_start, i);
    } else {
      auto spans = parse_inline(trim_right(joined), depth + 1);
      if (not spans.empty()) {
        auto block = Block { };
        block.kind = Block::Kind::PARAGRAPH;
        block.spans = std::move(spans);
        emit(std::move(block), block_start, i);
      }
    }
  }
  return blocks;
}

} // namespace

Document parse(std::string_view markdown) {
  auto lines = split_lines(markdown);
  auto document = Document { };
  document.blocks = parse_blocks(lines, 0);
  return document;
}

namespace {

struct SourceLines {
  std::vector<std::string> lines;
  std::vector<std::size_t> offsets;
};

// Splits `text` whose first byte starts at `base` in the source; offsets are
// absolute byte positions of each line start.
SourceLines split_source_lines(std::string_view text, std::size_t base) {
  auto info = SourceLines { };
  auto start = std::size_t { 0 };
  while (start < text.size()) {
    auto const newline = text.find('\n', start);
    auto const stop = newline == std::string_view::npos ? text.size() : newline;
    auto line = std::string(text.substr(start, stop - start));
    if (not line.empty() and line.back() == '\r') {
      line.pop_back();
    }
    info.lines.push_back(std::move(line));
    info.offsets.push_back(base + start);
    if (newline == std::string_view::npos) {
      break;
    }
    start = newline + 1;
  }
  return info;
}

// Maps a parsed line span to the source bytes that cover the block, dropping
// trailing blank separator lines and keeping `end_override` for the last line.
struct ByteSpan {
  std::size_t begin = 0;
  std::size_t end = 0;
};

ByteSpan byte_span(SourceLines const &info, LineSpan span, std::size_t end_override) {
  auto begin = span.first;
  auto end = span.second;
  while (end > begin + 1 and is_blank(info.lines[end - 1])) {
    --end;
  }
  auto result = ByteSpan { };
  result.begin = info.offsets[begin];
  result.end = end < info.offsets.size() ? info.offsets[end] : end_override;
  return result;
}

}

void StreamParser::reset(std::string source) {
  this->source = std::move(source);
  this->pending.clear();
  this->pending_start = 0;
  this->tail_lines.clear();
  this->tail_line_offsets.clear();
  this->blocks.clear();
  this->block_spans.clear();
  this->stable_blocks = 0;
  ++this->revision;
  auto info = split_source_lines(this->source, 0);
  auto spans = std::vector<LineSpan> { };
  auto parsed = parse_blocks(info.lines, 0, nullptr, &spans);
  for (auto &block : parsed) {
    this->blocks.push_back(std::move(block));
  }
  for (auto const span : spans) {
    auto bytes = byte_span(info, span, this->source.size());
    this->block_spans.push_back({ bytes.begin, bytes.end });
  }
  this->stable_blocks = this->blocks.size();
}

void StreamParser::append(std::string_view bytes) {
  auto const base = this->source.size();
  this->source.append(bytes);
  auto start = std::size_t { 0 };
  while (true) {
    auto const newline = bytes.find('\n', start);
    if (newline == std::string_view::npos) {
      break;
    }
    auto const had_pending = not this->pending.empty();
    auto line = std::move(this->pending);
    this->pending.clear();
    auto const line_start = had_pending ? this->pending_start : base + start;
    line.append(bytes.substr(start, newline - start));
    if (not line.empty() and line.back() == '\r') {
      line.pop_back();
    }
    this->tail_lines.push_back(std::move(line));
    this->tail_line_offsets.push_back(line_start);
    start = newline + 1;
  }
  if (start < bytes.size()) {
    if (this->pending.empty()) {
      this->pending_start = base + start;
    }
    this->pending.append(bytes.substr(start));
  }
  if (start > 0) {
    this->parse_tail(false);
  }
}

void StreamParser::finish() {
  if (not this->pending.empty()) {
    if (this->pending.back() == '\r') {
      this->pending.pop_back();
    }
    this->tail_lines.push_back(std::move(this->pending));
    this->tail_line_offsets.push_back(this->pending_start);
    this->pending.clear();
  }
  this->parse_tail(true);
}

void StreamParser::parse_tail(bool final) {
  if (this->tail_lines.empty()) {
    return;
  }
  auto last_start = std::size_t { 0 };
  auto spans = std::vector<LineSpan> { };
  auto parsed = parse_blocks(this->tail_lines, 0, final ? nullptr : &last_start, &spans);
  this->blocks.resize(this->stable_blocks);
  this->block_spans.resize(this->stable_blocks);
  if (parsed.empty()) {
    // Blank lines cannot open a block; keeping them would re-scan them forever.
    this->tail_lines.clear();
    this->tail_line_offsets.clear();
    ++this->revision;
    return;
  }
  auto const complete_end = this->source.size() - this->pending.size();
  auto note_span = [&](LineSpan span) {
    auto begin = span.first;
    auto end = span.second;
    while (end > begin + 1 and is_blank(this->tail_lines[end - 1])) {
      --end;
    }
    auto begin_byte = this->tail_line_offsets[begin];
    auto end_byte = end < this->tail_line_offsets.size() ? this->tail_line_offsets[end] : complete_end;
    this->block_spans.push_back({ begin_byte, end_byte });
  };
  auto const committed = final ? parsed.size() : parsed.size() - 1;
  for (auto i = std::size_t { 0 }; i < committed; ++i) {
    this->blocks.push_back(std::move(parsed[i]));
    note_span(spans[i]);
    ++this->stable_blocks;
  }
  if (final) {
    this->tail_lines.clear();
    this->tail_line_offsets.clear();
  } else {
    this->blocks.push_back(std::move(parsed.back()));
    note_span(spans.back());
    this->tail_lines.erase(this->tail_lines.begin(), this->tail_lines.begin() + std::ptrdiff_t(last_start));
    this->tail_line_offsets.erase(this->tail_line_offsets.begin(), this->tail_line_offsets.begin() + std::ptrdiff_t(last_start));
  }
  ++this->revision;
}

void StreamParser::replace_range(std::size_t keep_blocks, std::size_t begin, std::size_t end, std::string_view markdown) {
  auto replacement = std::string(markdown);
  auto const has_after = end < this->source.size();
  if (has_after and not replacement.empty()) {
    if (replacement.back() != '\n') {
      replacement += '\n';
    }
    auto const blank = replacement.size() >= 2 and replacement[replacement.size() - 2] == '\n';
    if (not blank and this->source[end] != '\n') {
      replacement += '\n';
    }
  } else if (has_after and replacement.empty() and begin > 0 and this->source[end] != '\n') {
    // Deleting a block between two adjacent blocks keeps them separate.
    replacement = "\n";
  }
  this->source.replace(begin, end - begin, replacement);
  this->blocks.resize(keep_blocks);
  this->block_spans.resize(keep_blocks);
  this->stable_blocks = keep_blocks;
  this->tail_lines.clear();
  this->tail_line_offsets.clear();
  this->pending.clear();
  this->pending_start = 0;

  auto info = split_source_lines(std::string_view(this->source).substr(begin), begin);
  auto spans = std::vector<LineSpan> { };
  auto parsed = parse_blocks(info.lines, 0, nullptr, &spans);
  for (auto i = std::size_t { 0 }; i < parsed.size(); ++i) {
    this->blocks.push_back(std::move(parsed[i]));
    auto bytes = byte_span(info, spans[i], this->source.size());
    this->block_spans.push_back({ bytes.begin, bytes.end });
  }
  this->stable_blocks = this->blocks.size();
  ++this->revision;
}

bool StreamParser::replace_block(std::size_t index, std::string_view markdown) {
  if (index >= this->blocks.size()) {
    return false;
  }
  auto const begin = this->block_spans[index].begin;
  auto end = this->block_spans[index].end;
  if (index + 1 == this->blocks.size() and not this->pending.empty()) {
    end = this->source.size();
  }
  this->replace_range(index, begin, end, markdown);
  return true;
}

void StreamParser::replace_tail(std::string_view markdown) {
  if (this->blocks.empty()) {
    this->replace_range(0, 0, this->source.size(), markdown);
    return;
  }
  this->replace_block(this->blocks.size() - 1, markdown);
}

bool StreamParser::set_details_body(Block const *details, std::string_view markdown) {
  if (not details or details->kind != Block::Kind::DETAILS) {
    return false;
  }
  auto replace = [&](auto &&self, Block &block, int depth) -> bool {
    if (&block == details) {
      auto lines = split_lines(markdown);
      block.children = parse_blocks(lines, depth + 1);
      return true;
    }
    for (auto &child : block.children) {
      if (self(self, child, depth + 1)) {
        return true;
      }
    }
    return false;
  };
  for (auto &block : this->blocks) {
    if (replace(replace, block, 0)) {
      ++this->revision;
      return true;
    }
  }
  return false;
}

}
