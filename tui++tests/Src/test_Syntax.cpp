// Tests of the syntax highlighter: language lookup, the C-like scanner's
// token classes, the state carried across lines, and the token ranges a
// consumer may rely on (ordered, non-overlapping, inside the line).
#include <tui++/syntax/Syntax.h>

#include <cassert>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

using namespace tui;

namespace {

std::string text_of(std::string_view line, syntax::Token const &token) {
  return std::string(line.substr(std::size_t(token.offset), std::size_t(token.length)));
}

// The kind of the token covering the first occurrence of `word`; NONE when the
// word is unclassified.
syntax::TokenKind kind_of(std::string_view line, std::vector<syntax::Token> const &tokens, std::string_view word) {
  auto at = line.find(word);
  assert(at != std::string_view::npos);
  for (auto const &token : tokens) {
    if (std::size_t(token.offset) <= at and at < std::size_t(token.offset + token.length)) {
      return token.kind;
    }
  }
  return syntax::TokenKind::NONE;
}

void check_ranges(std::string_view line, std::vector<syntax::Token> const &tokens) {
  auto end = 0;
  for (auto const &token : tokens) {
    assert(token.offset >= end);
    assert(token.length > 0);
    assert(token.offset + token.length <= int(line.size()));
    assert(token.kind != syntax::TokenKind::NONE);
    end = token.offset + token.length;
  }
}

}

void test_Syntax() {
  std::fprintf(stderr, "test_Syntax: lexers, token classes, line states\n");

  // ---- lookup ----
  auto cpp = syntax::find("cpp");
  assert(cpp != nullptr);
  assert(cpp == syntax::find("C++"));
  assert(cpp == syntax::find(".cpp"));
  assert(cpp == syntax::find("cpp title=\"example\""));
  assert(cpp == syntax::find("hpp"));
  assert(syntax::find("js") != nullptr);
  assert(syntax::find("json") != nullptr);
  assert(syntax::find("bash") != nullptr);
  assert(syntax::find("text") == nullptr);
  assert(syntax::find("plaintext") == nullptr);
  assert(syntax::find("") == nullptr);
  assert(syntax::find("not-a-language") == nullptr);
  assert(syntax::token_name(syntax::TokenKind::MEMBER_FUNCTION) == "MemberFunction");
  assert(syntax::token_name(syntax::TokenKind::NONE).empty());

  // ---- C-like classes ----
  auto tokens = std::vector<syntax::Token> { };
  auto state = cpp->highlight("#include <string>", 0, tokens);
  check_ranges("#include <string>", tokens);
  assert(state == 0);
  assert(kind_of("#include <string>", tokens, "#include") == syntax::TokenKind::PREPROCESSOR);
  assert(kind_of("#include <string>", tokens, "string") == syntax::TokenKind::NONE);

  tokens.clear();
  auto line = std::string_view { "int value = 42; // note" };
  cpp->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "int") == syntax::TokenKind::TYPE);
  assert(kind_of(line, tokens, "value") == syntax::TokenKind::NONE);
  assert(kind_of(line, tokens, "42") == syntax::TokenKind::NUMBER);
  assert(kind_of(line, tokens, "// note") == syntax::TokenKind::COMMENT);
  assert(text_of(line, tokens.back()) == "// note");

  // A name before `::` is a namespace, a capitalized name a type, a call a
  // function, and the member access decides member data from member function.
  tokens.clear();
  line = "std::string name; auto x = compute(1); object.method(2); value.field;";
  cpp->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "std") == syntax::TokenKind::NAMESPACE);
  assert(kind_of(line, tokens, "auto") == syntax::TokenKind::KEYWORD);
  assert(kind_of(line, tokens, "compute") == syntax::TokenKind::FUNCTION);
  assert(kind_of(line, tokens, "method") == syntax::TokenKind::MEMBER_FUNCTION);
  assert(kind_of(line, tokens, "field") == syntax::TokenKind::MEMBER_DATA);

  tokens.clear();
  line = "auto view = make_component<MarkdownView>();";
  cpp->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "MarkdownView") == syntax::TokenKind::TYPE);

  // Macros and literals are constants; strings carry their quotes.
  tokens.clear();
  line = "if (MAX_SIZE == 3) return \"text\";";
  cpp->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "if") == syntax::TokenKind::KEYWORD);
  assert(kind_of(line, tokens, "return") == syntax::TokenKind::KEYWORD);
  assert(kind_of(line, tokens, "MAX_SIZE") == syntax::TokenKind::CONSTANT);
  assert(kind_of(line, tokens, "3") == syntax::TokenKind::NUMBER);
  assert(kind_of(line, tokens, "\"text\"") == syntax::TokenKind::STRING);

  // ---- the state carried across lines ----
  tokens.clear();
  state = cpp->highlight("/* open", 0, tokens);
  assert(state != 0);
  assert(tokens.size() == 1 and tokens[0].kind == syntax::TokenKind::COMMENT);
  tokens.clear();
  state = cpp->highlight("still the comment */ int x;", state, tokens);
  check_ranges("still the comment */ int x;", tokens);
  assert(state == 0);
  assert(text_of("still the comment */ int x;", tokens.front()) == "still the comment */");
  assert(kind_of("still the comment */ int x;", tokens, "int") == syntax::TokenKind::TYPE);

  tokens.clear();
  state = cpp->highlight("auto s = \"open", 0, tokens);
  assert(state != 0);
  assert(tokens.back().kind == syntax::TokenKind::STRING);
  tokens.clear();
  state = cpp->highlight("close\"; int y;", state, tokens);
  assert(state == 0);
  assert(text_of("close\"; int y;", tokens.front()) == "close\"");

  // ---- the other built-in languages ----
  auto js = syntax::find("js");
  tokens.clear();
  line = "const name = `template`;";
  js->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "const") == syntax::TokenKind::KEYWORD);
  assert(kind_of(line, tokens, "`template`") == syntax::TokenKind::STRING);

  auto json = syntax::find("json");
  tokens.clear();
  line = "{ \"key\": true, \"n\": 1 }";
  json->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "\"key\"") == syntax::TokenKind::STRING);
  assert(kind_of(line, tokens, "true") == syntax::TokenKind::CONSTANT);
  assert(kind_of(line, tokens, "1") == syntax::TokenKind::NUMBER);

  auto shell = syntax::find("sh");
  tokens.clear();
  line = "export PATH=/bin # where";
  shell->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "export") == syntax::TokenKind::KEYWORD);
  assert(kind_of(line, tokens, "PATH") == syntax::TokenKind::CONSTANT);
  assert(kind_of(line, tokens, "# where") == syntax::TokenKind::COMMENT);

  // A `#` inside a word is not a shell comment.
  tokens.clear();
  line = "echo a#b";
  shell->highlight(line, 0, tokens);
  assert(tokens.empty());

  // ---- ranges hold on a line with multi-byte text ----
  tokens.clear();
  line = "int caf\xC3\xA9 = \"\xE6\x97\xA5\";";
  cpp->highlight(line, 0, tokens);
  check_ranges(line, tokens);
  assert(kind_of(line, tokens, "int") == syntax::TokenKind::TYPE);
  assert(kind_of(line, tokens, "\"\xE6\x97\xA5\"") == syntax::TokenKind::STRING);
}
