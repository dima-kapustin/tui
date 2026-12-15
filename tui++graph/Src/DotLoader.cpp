#include <tui++/graph/DotLoader.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::graph {

namespace {

enum class TokenKind {
  END,
  ID,
  STRING,
  LBRACE,
  RBRACE,
  LBRACKET,
  RBRACKET,
  EQUALS,
  COMMA,
  SEMI,
  COLON,
  ARROW,
  DASH,
};

struct Token {
  TokenKind kind = TokenKind::END;
  std::string text;
};

std::string to_lower(std::string_view text) {
  auto result = std::string { };
  result.reserve(text.size());
  for (auto c : text) {
    result.push_back(char(std::tolower(static_cast<unsigned char>(c))));
  }
  return result;
}

bool is_hex(char c) {
  return std::isxdigit(static_cast<unsigned char>(c)) != 0;
}

int hex_value(char c) {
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

std::optional<Color> parse_color(std::string_view text) {
  if (text.empty()) {
    return std::nullopt;
  }
  if (text[0] == '#') {
    if (text.size() == 7) {
      auto value = 0;
      for (auto i = std::size_t { 1 }; i < 7; ++i) {
        auto const digit = hex_value(text[i]);
        if (digit < 0) {
          return std::nullopt;
        }
        value = (value << 4) | digit;
      }
      return Color { uint8_t((value >> 16) & 0xFF), uint8_t((value >> 8) & 0xFF), uint8_t(value & 0xFF) };
    }
    if (text.size() == 4) {
      auto value = 0;
      for (auto i = std::size_t { 1 }; i < 4; ++i) {
        auto const digit = hex_value(text[i]);
        if (digit < 0) {
          return std::nullopt;
        }
        value = (value << 4) | digit;
      }
      auto const r = uint8_t(((value >> 8) & 0xF) * 17);
      auto const g = uint8_t(((value >> 4) & 0xF) * 17);
      auto const b = uint8_t((value & 0xF) * 17);
      return Color { r, g, b };
    }
    return std::nullopt;
  }
  auto const name = to_lower(text);
  if (name == "red") {
    return Color { uint8_t(255), uint8_t(0), uint8_t(0) };
  }
  if (name == "green") {
    return Color { uint8_t(0), uint8_t(128), uint8_t(0) };
  }
  if (name == "blue") {
    return Color { uint8_t(0), uint8_t(0), uint8_t(255) };
  }
  if (name == "yellow") {
    return Color { uint8_t(255), uint8_t(215), uint8_t(0) };
  }
  if (name == "orange") {
    return Color { uint8_t(255), uint8_t(140), uint8_t(0) };
  }
  if (name == "purple") {
    return Color { uint8_t(128), uint8_t(0), uint8_t(128) };
  }
  if (name == "magenta") {
    return Color { uint8_t(255), uint8_t(0), uint8_t(255) };
  }
  if (name == "cyan") {
    return Color { uint8_t(0), uint8_t(200), uint8_t(220) };
  }
  if (name == "pink") {
    return Color { uint8_t(255), uint8_t(150), uint8_t(190) };
  }
  if (name == "brown") {
    return Color { uint8_t(150), uint8_t(90), uint8_t(50) };
  }
  if (name == "black") {
    return Color { uint8_t(0), uint8_t(0), uint8_t(0) };
  }
  if (name == "white") {
    return Color { uint8_t(255), uint8_t(255), uint8_t(255) };
  }
  if (name == "gray" or name == "grey") {
    return Color { uint8_t(128), uint8_t(128), uint8_t(128) };
  }
  return std::nullopt;
}

struct LexResult {
  std::vector<Token> tokens;
  std::string error;
};

LexResult tokenize(std::string_view text) {
  LexResult result;
  auto add = [&](TokenKind kind, std::string text = { }) {
    result.tokens.push_back({ kind, std::move(text) });
  };
  auto i = std::size_t { 0 };
  auto const stop_bare = [&](std::size_t pos) {
    if (pos >= text.size()) {
      return true;
    }
    auto const c = text[pos];
    if (std::isspace(static_cast<unsigned char>(c))) {
      return true;
    }
    if (c == '{' or c == '}' or c == '[' or c == ']' or c == '=' or c == ',' or c == ';' or c == ':' or c == '"') {
      return true;
    }
    if (c == '-' and pos + 1 < text.size() and (text[pos + 1] == '>' or text[pos + 1] == '-')) {
      return true;
    }
    return false;
  };
  while (i < text.size()) {
    auto const c = text[i];
    if (std::isspace(static_cast<unsigned char>(c))) {
      ++i;
      continue;
    }
    if (c == '/' and i + 1 < text.size() and text[i + 1] == '/') {
      i += 2;
      while (i < text.size() and text[i] != '\n') {
        ++i;
      }
      continue;
    }
    if (c == '/' and i + 1 < text.size() and text[i + 1] == '*') {
      auto const close = text.find("*/", i + 2);
      if (close == std::string_view::npos) {
        result.error = "unterminated comment";
        return result;
      }
      i = close + 2;
      continue;
    }
    if (c == '#') {
      if (i + 6 < text.size() and is_hex(text[i + 1]) and is_hex(text[i + 2]) and is_hex(text[i + 3]) and
          is_hex(text[i + 4]) and is_hex(text[i + 5]) and is_hex(text[i + 6])) {
        add(TokenKind::ID, std::string(text.substr(i, 7)));
        i += 7;
        continue;
      }
      while (i < text.size() and text[i] != '\n') {
        ++i;
      }
      continue;
    }
    if (c == '"') {
      ++i;
      auto value = std::string { };
      auto closed = false;
      while (i < text.size()) {
        auto const ch = text[i++];
        if (ch == '"') {
          closed = true;
          break;
        }
        if (ch == '\\' and i < text.size()) {
          auto const next = text[i++];
          if (next == 'n' or next == 'l' or next == 'r') {
            value.push_back('\n');
          } else if (next == '"' or next == '\\') {
            value.push_back(next);
          } else {
            value.push_back(next);
          }
        } else {
          value.push_back(ch);
        }
      }
      if (not closed) {
        result.error = "unterminated string";
        return result;
      }
      add(TokenKind::STRING, std::move(value));
      continue;
    }
    switch (c) {
    case '{':
      add(TokenKind::LBRACE);
      ++i;
      continue;
    case '}':
      add(TokenKind::RBRACE);
      ++i;
      continue;
    case '[':
      add(TokenKind::LBRACKET);
      ++i;
      continue;
    case ']':
      add(TokenKind::RBRACKET);
      ++i;
      continue;
    case '=':
      add(TokenKind::EQUALS);
      ++i;
      continue;
    case ',':
      add(TokenKind::COMMA);
      ++i;
      continue;
    case ';':
      add(TokenKind::SEMI);
      ++i;
      continue;
    case ':':
      add(TokenKind::COLON);
      ++i;
      continue;
    default:
      break;
    }
    if (c == '-' and i + 1 < text.size() and text[i + 1] == '>') {
      add(TokenKind::ARROW);
      i += 2;
      continue;
    }
    if (c == '-' and i + 1 < text.size() and text[i + 1] == '-') {
      add(TokenKind::DASH);
      i += 2;
      continue;
    }
    auto start = i;
    while (not stop_bare(i)) {
      ++i;
    }
    if (i == start) {
      result.error = "unexpected character";
      return result;
    }
    add(TokenKind::ID, std::string(text.substr(start, i - start)));
  }
  add(TokenKind::END);
  return result;
}

using Attributes = std::map<std::string, std::string>;

class Parser {
  std::vector<Token> const &tokens;
  std::size_t index = 0;
  Graph &graph;
  Attributes node_defaults;
  Attributes edge_defaults;
  std::string &error;

  Token const& peek() const {
    return this->tokens[this->index];
  }

  Token const& advance() {
    auto const &current = this->tokens[this->index];
    if (this->index + 1 < this->tokens.size()) {
      ++this->index;
    }
    return current;
  }

  bool is_id(Token const &token) const {
    return token.kind == TokenKind::ID or token.kind == TokenKind::STRING;
  }

  bool fail(std::string message) {
    if (this->error.empty()) {
      this->error = std::move(message);
    }
    return false;
  }

  bool parse_attributes(Attributes &attrs) {
    if (peek().kind != TokenKind::LBRACKET) {
      return true;
    }
    while (peek().kind == TokenKind::LBRACKET) {
      advance();
      while (peek().kind != TokenKind::RBRACKET and peek().kind != TokenKind::END) {
        if (peek().kind == TokenKind::COMMA or peek().kind == TokenKind::SEMI) {
          advance();
          continue;
        }
        if (not is_id(peek())) {
          return fail("expected attribute name");
        }
        auto key = to_lower(advance().text);
        if (peek().kind != TokenKind::EQUALS) {
          return fail("expected '=' after attribute '"+ key +"'");
        }
        advance();
        if (not is_id(peek())) {
          return fail("expected attribute value for '"+ key +"'");
        }
        auto value = advance().text;
        attrs[std::move(key)] = std::move(value);
      }
      if (peek().kind != TokenKind::RBRACKET) {
        return fail("expected ']'");
      }
      advance();
    }
    return true;
  }

  void apply_node_attributes(Node &node, Attributes const &attrs) {
    for (auto const &[key, value] : attrs) {
      if (key == "label") {
        node.label = value;
      } else if (key == "color") {
        if (auto color = parse_color(value)) {
          node.color = color;
        }
      } else if (key == "shape") {
        auto const shape = to_lower(value);
        if (shape == "rounded" or shape == "round") {
          node.shape = NodeShape::ROUNDED;
        } else if (shape == "box" or shape == "rect" or shape == "rectangle" or shape == "square") {
          node.shape = NodeShape::SQUARE;
        }
      }
    }
  }

  void apply_edge_attributes(Edge &edge, Attributes const &attrs) {
    for (auto const &[key, value] : attrs) {
      if (key == "label") {
        edge.label = value;
        std::replace(edge.label.begin(), edge.label.end(), '\n', ' ');
      } else if (key == "color") {
        if (auto color = parse_color(value)) {
          edge.color = color;
        }
      } else if (key == "weight") {
        auto weight = 1.0;
        auto const *begin = value.data();
        auto const *end = value.data() + value.size();
        if (auto parsed = std::from_chars(begin, end, weight); parsed.ec == std::errc { } and parsed.ptr == end) {
          edge.weight = weight;
        }
      }
    }
  }

  std::size_t ensure_node(std::string const &id, Attributes const *explicit_attrs) {
    auto const existing = graph.find_node(id);
    auto const is_new = existing == Graph::npos;
    auto const idx = graph.add_node(id);
    auto &node = graph.get_nodes()[idx];
    if (is_new) {
      apply_node_attributes(node, this->node_defaults);
    }
    if (explicit_attrs) {
      apply_node_attributes(node, *explicit_attrs);
    }
    return idx;
  }

  std::string parse_node_ref() {
    auto id = advance().text;
    if (peek().kind == TokenKind::COLON) {
      advance();
      if (is_id(peek())) {
        advance();
      }
      if (peek().kind == TokenKind::COLON) {
        advance();
        if (is_id(peek())) {
          advance();
        }
      }
    }
    return id;
  }

  bool parse_statement() {
    if (peek().kind == TokenKind::SEMI or peek().kind == TokenKind::COMMA) {
      advance();
      return true;
    }
    if (not is_id(peek())) {
      return fail("expected statement");
    }
    auto const word = to_lower(peek().text);
    if ((word == "graph" or word == "node" or word == "edge") and this->tokens[this->index + 1].kind == TokenKind::LBRACKET) {
      advance();
      auto attrs = Attributes { };
      if (not parse_attributes(attrs)) {
        return false;
      }
      if (word == "node") {
        for (auto const &[key, value] : attrs) {
          this->node_defaults[key] = value;
        }
      } else if (word == "edge") {
        for (auto const &[key, value] : attrs) {
          this->edge_defaults[key] = value;
        }
      }
      return true;
    }

    auto const first_id = parse_node_ref();
    if (peek().kind == TokenKind::ARROW or peek().kind == TokenKind::DASH) {
      auto chain = std::vector<std::size_t> { };
      chain.push_back(ensure_node(first_id, nullptr));
      auto created = std::vector<std::size_t> { };
      while (peek().kind == TokenKind::ARROW or peek().kind == TokenKind::DASH) {
        advance();
        if (not is_id(peek())) {
          return fail("expected node after edge operator");
        }
        auto next_id = parse_node_ref();
        chain.push_back(ensure_node(next_id, nullptr));
        auto const edge_index = graph.add_edge(chain[chain.size() - 2], chain.back());
        if (edge_index == Graph::npos) {
          return fail("invalid edge endpoint");
        }
        created.push_back(edge_index);
      }
      auto attrs = Attributes { };
      if (not parse_attributes(attrs)) {
        return false;
      }
      for (auto edge_index : created) {
        apply_edge_attributes(graph.get_edges()[edge_index], this->edge_defaults);
        apply_edge_attributes(graph.get_edges()[edge_index], attrs);
      }
      return true;
    }

    auto attrs = Attributes { };
    if (not parse_attributes(attrs)) {
      return false;
    }
    ensure_node(first_id, attrs.empty() ? nullptr : &attrs);
    return true;
  }

public:
  Parser(std::vector<Token> const &tokens, Graph &graph, std::string &error) :
      tokens(tokens), graph(graph), error(error) {
  }

  bool parse_body() {
    if (peek().kind != TokenKind::LBRACE) {
      return fail("expected '{'");
    }
    advance();
    while (peek().kind != TokenKind::RBRACE and peek().kind != TokenKind::END) {
      if (not parse_statement()) {
        return false;
      }
    }
    if (peek().kind != TokenKind::RBRACE) {
      return fail("expected '}'");
    }
    advance();
    return true;
  }
};

}

DotLoadResult parse_dot(std::string_view text) {
  auto result = DotLoadResult { };
  auto lexed = tokenize(text);
  if (not lexed.error.empty()) {
    result.error = std::move(lexed.error);
    return result;
  }
  auto const &tokens = lexed.tokens;
  auto index = std::size_t { 0 };
  if (index >= tokens.size() or tokens[index].kind != TokenKind::ID) {
    result.error = "expected digraph or graph";
    return result;
  }
  auto const keyword = to_lower(tokens[index].text);
  auto directed = true;
  if (keyword == "digraph") {
    directed = true;
  } else if (keyword == "graph") {
    directed = false;
  } else {
    result.error = "expected digraph or graph";
    return result;
  }
  auto parser_tokens = std::vector<Token> { };
  parser_tokens.reserve(tokens.size());
  auto rest = std::size_t { 1 };
  if (rest < tokens.size() and
      (tokens[rest].kind == TokenKind::ID or tokens[rest].kind == TokenKind::STRING) and
      tokens[rest].kind != TokenKind::LBRACE) {
    ++rest;
  }
  for (auto i = rest; i < tokens.size(); ++i) {
    parser_tokens.push_back(tokens[i]);
  }
  if (parser_tokens.empty() or parser_tokens[0].kind != TokenKind::LBRACE) {
    result.error = "expected '{' after graph header";
    return result;
  }
  result.graph = Graph { directed };
  auto error = std::string { };
  auto parser = Parser(parser_tokens, result.graph, error);
  if (not parser.parse_body()) {
    result.error = std::move(error);
  }
  return result;
}

}
