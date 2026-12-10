#include <tui++/syntax/Syntax.h>

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <utility>

namespace tui::syntax {
namespace {

char lower(char c) {
  return char(std::tolower(static_cast<unsigned char>(c)));
}

bool is_ident_start(char c) {
  return std::isalpha(static_cast<unsigned char>(c)) or c == '_';
}

bool is_ident(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) or c == '_';
}

bool is_space(char c) {
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}

bool contains(std::vector<std::string_view> const &words, std::string_view word) {
  return std::find(words.begin(), words.end(), word) != words.end();
}

// An all-uppercase identifier is a macro or a constant by convention
// (MAX_SIZE, HTTP_OK); a single letter stays a name.
bool all_caps(std::string_view word) {
  auto letter = false;
  for (auto c : word) {
    if (std::islower(static_cast<unsigned char>(c))) {
      return false;
    }
    if (std::isupper(static_cast<unsigned char>(c))) {
      letter = true;
    } else if (not std::isdigit(static_cast<unsigned char>(c)) and c != '_') {
      return false;
    }
  }
  return letter and word.size() > 1;
}

// A capitalized name is a type by convention (MarkdownView, Foo); the all-caps
// constants were classified before this test.
bool starts_upper(std::string_view word) {
  return not word.empty() and std::isupper(static_cast<unsigned char>(word.front())) and not all_caps(word);
}

// The identifier at `at` follows `.` or `->`: the lexer can tell a member from
// a free name without semantic knowledge.
bool member_access(std::string_view line, std::size_t at) {
  auto i = at;
  while (i > 0 and (line[i - 1] == ' ' or line[i - 1] == '\t')) {
    --i;
  }
  if (i > 0 and line[i - 1] == '.') {
    return true;
  }
  return i > 1 and line[i - 1] == '>' and line[i - 2] == '-';
}

struct QuoteEnd {
  std::size_t position;
  bool closed;
};

// The position of `quote` from `from`, honoring backslash escapes, and whether
// it was found; an unterminated quote ends at the line.
QuoteEnd find_quote_end(std::string_view line, std::size_t from, char quote, bool escapes) {
  auto i = from;
  while (i < line.size()) {
    if (escapes and line[i] == '\\') {
      i += 2;
      continue;
    }
    if (line[i] == quote) {
      return { i, true };
    }
    ++i;
  }
  return { line.size(), false };
}

// The carry states; the language decides which of them a scan can enter.
enum State : LineState {
  TOP = 0,
  BLOCK_COMMENT = 1,
  DOUBLE_QUOTE = 2,
  SINGLE_QUOTE = 3,
  BACKTICK = 4,
};

enum class Language { CPP, JS, JSON, SHELL };

// One C-like scanner for the languages whose strings, comments and access
// syntax share a shape; the keyword tables and the flags decide the rest.
class CLikeHighlighter final: public Highlighter {
  using enum TokenKind;

  std::string_view name_;
  Language language_;
  std::vector<std::string_view> keywords_;
  std::vector<std::string_view> types_;
  std::vector<std::string_view> constants_;

  bool block_comments() const {
    return language_ == Language::CPP or language_ == Language::JS;
  }

  bool slash_comments() const {
    return language_ == Language::CPP or language_ == Language::JS;
  }

  bool hash_comments() const {
    return language_ == Language::SHELL;
  }

  bool preprocessor() const {
    return language_ == Language::CPP;
  }

  bool single_quote_string() const {
    return language_ != Language::JSON;
  }

  bool backtick_string() const {
    return language_ == Language::JS;
  }

  // A shell single-quoted string is literal; the C-like languages escape.
  bool escape_in_single_quote() const {
    return language_ != Language::SHELL;
  }

public:
  CLikeHighlighter(std::string_view name, Language language,
                   std::initializer_list<std::string_view> keywords,
                   std::initializer_list<std::string_view> types,
                   std::initializer_list<std::string_view> constants) :
      name_(name), language_(language), keywords_(keywords), types_(types), constants_(constants) {
  }

  std::string_view name() const override {
    return this->name_;
  }

  LineState highlight(std::string_view line, LineState state, std::vector<Token> &out) const override {
    auto emit = [&out](std::size_t from, std::size_t to, TokenKind kind) {
      if (to > from) {
        out.push_back(Token { int(from), int(to - from), kind });
      }
    };

    auto i = std::size_t { 0 };
    // Resume a token carried from the previous line: its tail is one token up
    // to the terminator (inclusive), and fresh scanning starts after it.
    if (state == BLOCK_COMMENT) {
      auto close = line.find("*/");
      if (close == std::string_view::npos) {
        emit(0, line.size(), COMMENT);
        return BLOCK_COMMENT;
      }
      emit(0, close + 2, COMMENT);
      i = close + 2;
      state = TOP;
    } else if (state == DOUBLE_QUOTE or state == SINGLE_QUOTE or state == BACKTICK) {
      auto quote = state == DOUBLE_QUOTE ? '"' : state == SINGLE_QUOTE ? '\'' : '`';
      auto escapes = state != SINGLE_QUOTE or this->escape_in_single_quote();
      auto end = find_quote_end(line, 0, quote, escapes);
      emit(0, end.closed ? end.position + 1 : line.size(), STRING);
      if (not end.closed) {
        return state;
      }
      i = end.position + 1;
      state = TOP;
    }

    // A `#` directive is recognized only before any other character of the
    // line; the flag is cleared once the scan passes whitespace.
    auto line_indent = true;
    while (i < line.size()) {
      auto c = line[i];
      auto next = i + 1 < line.size() ? line[i + 1] : '\0';

      if (this->preprocessor() and c == '#' and line_indent) {
        auto directive = i + 1;
        while (directive < line.size() and (line[directive] == ' ' or line[directive] == '\t')) {
          ++directive;
        }
        auto end = directive;
        while (end < line.size() and is_ident(line[end])) {
          ++end;
        }
        if (end > directive) {
          emit(i, end, PREPROCESSOR);
          i = end;
          line_indent = false;
          continue;
        }
      }
      if (c != ' ' and c != '\t') {
        line_indent = false;
      }

      if (this->block_comments() and c == '/' and next == '*') {
        auto close = line.find("*/", i + 2);
        if (close == std::string_view::npos) {
          emit(i, line.size(), COMMENT);
          return BLOCK_COMMENT;
        }
        emit(i, close + 2, COMMENT);
        i = close + 2;
        continue;
      }
      if (this->slash_comments() and c == '/' and next == '/') {
        emit(i, line.size(), COMMENT);
        return TOP;
      }
      if (this->hash_comments() and c == '#' and (i == 0 or is_space(line[i - 1]))) {
        emit(i, line.size(), COMMENT);
        return TOP;
      }

      if (c == '"' or (c == '\'' and this->single_quote_string()) or (c == '`' and this->backtick_string())) {
        auto escapes = c != '\'' or this->escape_in_single_quote();
        auto end = find_quote_end(line, i + 1, c, escapes);
        emit(i, end.closed ? end.position + 1 : line.size(), STRING);
        if (not end.closed) {
          return c == '"' ? DOUBLE_QUOTE : c == '\'' ? SINGLE_QUOTE : BACKTICK;
        }
        i = end.position + 1;
        continue;
      }

      if (std::isdigit(static_cast<unsigned char>(c)) or
          (c == '.' and std::isdigit(static_cast<unsigned char>(next)))) {
        auto end = i + 1;
        auto dot = c == '.';
        while (end < line.size()) {
          auto d = line[end];
          if (std::isalnum(static_cast<unsigned char>(d)) or d == '_' or d == '\'') {
            ++end;
            continue;
          }
          if (d == '.' and not dot) {
            dot = true;
            ++end;
            continue;
          }
          break;
        }
        emit(i, end, NUMBER);
        i = end;
        continue;
      }

      if (is_ident_start(c)) {
        auto end = i + 1;
        while (end < line.size() and is_ident(line[end])) {
          ++end;
        }
        auto word = line.substr(i, end - i);
        auto kind = TokenKind::NONE;
        if (contains(this->types_, word)) {
          kind = TokenKind::TYPE;
        } else if (contains(this->constants_, word)) {
          kind = TokenKind::CONSTANT;
        } else if (contains(this->keywords_, word)) {
          kind = TokenKind::KEYWORD;
        } else if (all_caps(word)) {
          kind = TokenKind::CONSTANT;
        } else if (end + 1 < line.size() and line[end] == ':' and line[end + 1] == ':') {
          kind = TokenKind::NAMESPACE;
        } else if (member_access(line, i)) {
          kind = end < line.size() and line[end] == '(' ? TokenKind::MEMBER_FUNCTION : TokenKind::MEMBER_DATA;
        } else if (starts_upper(word)) {
          kind = TokenKind::TYPE;
        } else if (end < line.size() and line[end] == '(') {
          kind = TokenKind::FUNCTION;
        }
        if (kind != TokenKind::NONE) {
          emit(i, end, kind);
        }
        i = end;
        continue;
      }

      ++i;
    }
    return state;
  }
};

std::shared_ptr<Highlighter const> c_like(std::string_view name, Language language,
    std::initializer_list<std::string_view> keywords,
    std::initializer_list<std::string_view> types,
    std::initializer_list<std::string_view> constants) {
  return std::make_shared<CLikeHighlighter>(name, language, keywords, types, constants);
}

std::string first_word(std::string_view info) {
  while (not info.empty() and is_space(info.front())) {
    info.remove_prefix(1);
  }
  auto end = std::size_t { 0 };
  while (end < info.size() and not is_space(info[end])) {
    ++end;
  }
  auto word = info.substr(0, end);
  if (not word.empty() and word.front() == '.') {
    word.remove_prefix(1);
  }
  auto result = std::string { };
  result.reserve(word.size());
  for (auto c : word) {
    result += lower(c);
  }
  return result;
}

std::unordered_map<std::string, std::shared_ptr<Highlighter const>> const &lexers() {
  static auto const map = [] {
    auto map = std::unordered_map<std::string, std::shared_ptr<Highlighter const>> { };
    auto add = [&map](std::shared_ptr<Highlighter const> const &lexer, std::initializer_list<std::string_view> names) {
      for (auto name : names) {
        map.emplace(std::string(name), lexer);
      }
    };

    add(c_like("cpp", Language::CPP,
            { "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "break", "case",
                "catch", "class", "co_await", "co_return", "co_yield", "compl", "concept", "const",
                "consteval", "constexpr", "constinit", "const_cast", "continue", "decltype", "default",
                "delete", "do", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "for",
                "friend", "goto", "if", "inline", "mutable", "namespace", "new", "noexcept", "not", "not_eq",
                "operator", "or", "or_eq", "private", "protected", "public", "register", "reinterpret_cast",
                "requires", "return", "sizeof", "static", "static_assert", "static_cast", "struct", "switch",
                "template", "this", "thread_local", "throw", "try", "typedef", "typeid", "typename", "union",
                "using", "virtual", "volatile", "while", "xor", "xor_eq" },
            { "bool", "char", "char8_t", "char16_t", "char32_t", "double", "float", "int", "long", "short",
                "signed", "unsigned", "void", "wchar_t", "size_t", "ssize_t", "ptrdiff_t", "int8_t", "int16_t",
                "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t", "intptr_t", "uintptr_t" },
            { "true", "false", "nullptr" }),
        { "cpp", "c++", "cxx", "cc", "c", "h", "hpp", "hxx", "hh" });

    add(c_like("js", Language::JS,
            { "async", "await", "break", "case", "catch", "class", "const", "continue", "debugger", "default",
                "delete", "do", "else", "export", "extends", "finally", "for", "from", "function", "get", "if",
                "import", "in", "instanceof", "let", "new", "of", "return", "set", "static", "super", "switch",
                "this", "throw", "try", "typeof", "var", "void", "while", "with", "yield" },
            { "Array", "ArrayBuffer", "BigInt", "Boolean", "Date", "Error", "Function", "JSON", "Map", "Math",
                "Number", "Object", "Promise", "Proxy", "RegExp", "Set", "String", "Symbol", "WeakMap", "WeakSet" },
            { "true", "false", "null", "undefined", "NaN", "Infinity" }),
        { "js", "javascript", "mjs", "cjs" });

    add(c_like("json", Language::JSON,
            std::initializer_list<std::string_view> { },
            std::initializer_list<std::string_view> { },
            { "true", "false", "null" }),
        { "json" });

    add(c_like("shell", Language::SHELL,
            { "break", "case", "continue", "coproc", "declare", "do", "done", "elif", "else", "esac", "eval",
                "exec", "exit", "export", "fi", "for", "function", "if", "in", "local", "readonly", "return",
                "select", "set", "shift", "then", "time", "typeset", "unset", "until", "while" },
            std::initializer_list<std::string_view> { },
            { "true", "false" }),
        { "sh", "bash", "shell", "zsh" });

    return map;
  }();
  return map;
}

} // namespace

std::shared_ptr<Highlighter const> find(std::string_view info) {
  auto const &map = lexers();
  auto it = map.find(first_word(info));
  return it == map.end() ? nullptr : it->second;
}

std::string_view token_name(TokenKind kind) {
  switch (kind) {
    case TokenKind::KEYWORD:
      return "Keyword";
    case TokenKind::TYPE:
      return "Type";
    case TokenKind::NAMESPACE:
      return "Namespace";
    case TokenKind::FUNCTION:
      return "Function";
    case TokenKind::MEMBER_FUNCTION:
      return "MemberFunction";
    case TokenKind::MEMBER_DATA:
      return "MemberData";
    case TokenKind::CONSTANT:
      return "Constant";
    case TokenKind::STRING:
      return "String";
    case TokenKind::NUMBER:
      return "Number";
    case TokenKind::COMMENT:
      return "Comment";
    case TokenKind::PREPROCESSOR:
      return "Preprocessor";
    case TokenKind::NONE:
      break;
  }
  return { };
}

}
