#pragma once

#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

namespace tui::syntax {

// The token classes a highlighter classifies text into. A class names the
// theme block a component styles it with:
//   - Syntax.<name>.ForegroundColor, .BackgroundColor and .Font nested in the
//     component's scope,
//   - text that is not classified keeps the component's foreground.
// Preprocessor, operator and punctuation character runs that are not listed
// here are deliberately left to that foreground.
enum class TokenKind {
  NONE,
  KEYWORD,
  TYPE,
  NAMESPACE,
  FUNCTION,
  MEMBER_FUNCTION,
  MEMBER_DATA,
  CONSTANT,
  STRING,
  NUMBER,
  COMMENT,
  PREPROCESSOR,
};

// One classified byte range of a line: tokens of a line are in order and do
// not overlap; the bytes between them are unclassified.
struct Token {
  int offset = 0;
  int length = 0;
  TokenKind kind = TokenKind::NONE;
};

// A lexer's carry between lines (an open block comment, an unterminated
// string). 0 is the top-level state; consumers treat the value as opaque.
using LineState = int;

// Lines longer than this are not scanned: the bound keeps a pathological
// single-line file from being copied and lexed whole.
constexpr std::size_t MAX_HIGHLIGHT_LINE = 16 * 1024;

// A lexer for one language. highlight() scans `line` (without its newline)
// starting in `state`, appends its tokens to `out`, and returns the state the
// next line begins with.
class Highlighter {
public:
  virtual ~Highlighter() = default;
  virtual std::string_view name() const = 0;
  virtual LineState highlight(std::string_view line, LineState state, std::vector<Token> &out) const = 0;
};

// The built-in lexer for a fence info word or a file extension: the first
// word, case-insensitive, a leading '.' ignored. Returns nullptr when the
// language is not highlighted (plain text, an empty info string, an unknown
// name). The returned lexer is shared and immutable.
std::shared_ptr<Highlighter const> find(std::string_view info);

// The theme name of `kind` ("Keyword", "MemberFunction", ...); empty for NONE.
std::string_view token_name(TokenKind kind);

}
