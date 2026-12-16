// Exercises the markdown parser: block structure, inline styles, links and
// images, the GFM table subset, the basic HTML mapping, entity decoding and the
// literal fallback for input the subset does not recognize.
#include <tui++/markdown/Markdown.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace md = tui::markdown;
using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

#define CHECK_DUMP(markdown, expected)                                                                                 \
  do {                                                                                                                 \
    auto actual = dump(markdown);                                                                                      \
    auto wanted = std::string(expected);                                                                               \
    if (actual != wanted) {                                                                                            \
      std::fprintf(stderr, "FAIL %s:%d\n  expected: %s\n  actual:   %s\n", __FILE__, __LINE__, wanted.c_str(),         \
                   actual.c_str());                                                                                    \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

std::string escape_text(std::string_view text) {
  auto out = std::string { };
  for (char c : text) {
    if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else if (c == '\r') {
      out += "\\r";
    } else {
      out += c;
    }
  }
  return out;
}

std::string span_dump(md::Span const &span) {
  auto marks = std::string { };
  if (span.attributes & Attribute::BOLD) {
    marks += 'B';
  }
  if (span.attributes & Attribute::ITALIC) {
    marks += 'I';
  }
  if (span.attributes & Attribute::CROSSED_OUT) {
    marks += 'S';
  }
  if (span.attributes & Attribute::UNDERLINE) {
    marks += 'U';
  }
  if (span.code) {
    marks += 'C';
  }
  if (not span.style_class.empty()) {
    marks += '.';
    marks += span.style_class;
  }
  auto out = "'" + escape_text(span.text) + "'";
  if (not marks.empty()) {
    out += "{" + marks + "}";
  }
  if (span.link) {
    out += "<" + span.link->get_uri() + ">";
  }
  return out;
}

std::string spans_dump(std::vector<md::Span> const &spans) {
  auto out = std::string { };
  for (auto i = std::size_t(0); i < spans.size(); ++i) {
    if (i != 0) {
      out += ' ';
    }
    out += span_dump(spans[i]);
  }
  return out;
}

std::string alignment_dump(md::Alignment alignment) {
  return alignment == md::Alignment::CENTER ? "C" : alignment == md::Alignment::RIGHT ? "R" : "L";
}

std::string block_suffix(md::Block const &block) {
  auto out = std::string { };
  if (not block.style_class.empty()) {
    out += " class=" + block.style_class;
  }
  if (not block.callout.empty()) {
    out += " callout=" + block.callout;
  }
  return out;
}

std::string block_dump(md::Block const &block, int indent) {
  auto pad = std::string(std::size_t(indent), ' ');
  auto out = pad;
  switch (block.kind) {
  case md::Block::Kind::PARAGRAPH:
    out += "P" + block_suffix(block) + " " + spans_dump(block.spans);
    break;
  case md::Block::Kind::HEADING:
    out += "H" + std::to_string(block.level) + block_suffix(block);
    if (not block.spans.empty()) {
      out += " " + spans_dump(block.spans);
    }
    break;
  case md::Block::Kind::CODE:
    out += "CODE info='" + escape_text(block.info) + "'";
    for (auto const &line : block.code_lines) {
      out += " |" + escape_text(line);
    }
    break;
  case md::Block::Kind::QUOTE:
    out += "QUOTE" + block_suffix(block);
    for (auto const &child : block.children) {
      out += "\n" + block_dump(child, indent + 2);
    }
    break;
  case md::Block::Kind::DIV:
    out += "DIV" + block_suffix(block);
    for (auto const &child : block.children) {
      out += "\n" + block_dump(child, indent + 2);
    }
    break;
  case md::Block::Kind::LIST:
    out += std::string("LIST ") + (block.ordered ? "ordered" : "bullet");
    if (block.ordered) {
      out += " start=" + std::to_string(block.start);
    }
    for (auto const &child : block.children) {
      out += "\n" + block_dump(child, indent + 2);
    }
    break;
  case md::Block::Kind::ITEM:
    out += "ITEM" + block_suffix(block);
    if (block.task) {
      out += block.checked ? " checked" : " unchecked";
    }
    if (not block.spans.empty()) {
      out += " " + spans_dump(block.spans);
    }
    for (auto const &child : block.children) {
      out += "\n" + block_dump(child, indent + 2);
    }
    break;
  case md::Block::Kind::RULE:
    out += "RULE" + block_suffix(block);
    break;
  case md::Block::Kind::TABLE:
    out += "TABLE align=";
    for (auto alignment : block.table.alignments) {
      out += alignment_dump(alignment);
    }
    for (auto const &cell : block.table.header) {
      out += "\n" + pad + "  TH[" + spans_dump(cell) + "]";
    }
    for (auto const &row : block.table.rows) {
      out += "\n" + pad + "  TR";
      for (auto const &cell : row) {
        out += "[" + spans_dump(cell) + "]";
      }
    }
    break;
  case md::Block::Kind::IMAGE:
    out += "IMAGE path='" + escape_text(block.image_path) + "' alt='" + escape_text(block.image_alt) + "'";
    if (block.image_link) {
      out += " link=<" + block.image_link->get_uri() + ">";
    }
    break;
  case md::Block::Kind::DETAILS:
    out += "DETAILS";
    if (block.open) {
      out += " open";
    }
    out += block_suffix(block);
    if (not block.spans.empty()) {
      out += " " + spans_dump(block.spans);
    }
    for (auto const &child : block.children) {
      out += "\n" + block_dump(child, indent + 2);
    }
    break;
  }
  return out;
}

std::string dump(std::string_view markdown) {
  auto document = md::parse(markdown);
  auto out = std::string { };
  for (auto i = std::size_t(0); i < document.blocks.size(); ++i) {
    if (i != 0) {
      out += '\n';
    }
    out += block_dump(document.blocks[i], 0);
  }
  return out;
}

template<typename Blocks>
std::string blocks_dump(Blocks const &blocks, std::size_t count) {
  auto out = std::string { };
  for (auto i = std::size_t(0); i < count and i < blocks.size(); ++i) {
    if (i != 0) {
      out += '\n';
    }
    out += block_dump(blocks[i], 0);
  }
  return out;
}

std::string repeat(std::string_view part, int count) {
  auto out = std::string { };
  for (auto i = 0; i < count; ++i) {
    out += part;
  }
  return out;
}

}

void test_Markdown() {
  std::fprintf(stderr, "test_Markdown: blocks, inlines, tables and basic HTML\n");

  // Empty and whitespace-only input has no blocks.
  CHECK(md::parse("").blocks.empty());
  CHECK(md::parse("\n \n\t\r\n").blocks.empty());

  // Every Markdown block kind, including empty and closing-hash headings.
  CHECK_DUMP("# One\n\nText.\n\n###### Six\n\n---\n\n***\n", R"(H1 'One'
P 'Text.'
H6 'Six'
RULE
RULE)");
  CHECK_DUMP("#\n\n## Title ##\n\n### foo#\n\n#### foo ###", R"(H1
H2 'Title'
H3 'foo#'
H4 'foo')");

  // Fenced code keeps its info string and lines, strips the fence indent and
  // runs to the end when unclosed.
  CHECK_DUMP("```cpp\nint x = 1;\n\n  indented\n```\n\n~~~ text\nraw\n~~~\n\n```\nunclosed", R"(CODE info='cpp' |int x = 1; | |  indented
CODE info='text' |raw
CODE info='' |unclosed)");
  CHECK_DUMP("   ```lang  \n   x\n    y\n   ```\n\n````\na\n````", R"(CODE info='lang' |x | y
CODE info='' |a)");

  // Nested quotes and a quote holding a list.
  CHECK_DUMP("> one\n> > nested\n> two", R"(QUOTE
  P 'one'
  QUOTE
    P 'nested'
  P 'two')");
  CHECK_DUMP("> quote\n> - item", R"(QUOTE
  P 'quote'
  LIST bullet
    ITEM 'item')");
  CHECK_DUMP("> a\n>\n> b", R"(QUOTE
  P 'a'
  P 'b')");

  // Nested unordered/ordered lists, ordered start values and task items.
  CHECK_DUMP("- a\n  - b\n  - c\n- d\n\n3) three\n4) four", R"(LIST bullet
  ITEM 'a'
    LIST bullet
      ITEM 'b'
      ITEM 'c'
  ITEM 'd'
LIST ordered start=3
  ITEM 'three'
  ITEM 'four')");
  CHECK_DUMP("- [ ] todo\n- [x] done\n  - [X] nested", R"(LIST bullet
  ITEM unchecked 'todo'
  ITEM checked 'done'
    LIST bullet
      ITEM checked 'nested')");
  CHECK_DUMP("- a\n* b", R"(LIST bullet
  ITEM 'a'
LIST bullet
  ITEM 'b')");
  CHECK_DUMP("1. a\n1) b", R"(LIST ordered start=1
  ITEM 'a'
LIST ordered start=1
  ITEM 'b')");
  CHECK_DUMP("0. zero", R"(LIST ordered start=0
  ITEM 'zero')");

  // An item's first paragraph is its spans; later paragraphs and blocks are
  // its children.
  CHECK_DUMP("- one\n\n  two\n\n  > quoted\n\n  ```\n  code\n  ```\n\n- end", R"(LIST bullet
  ITEM 'one'
    P 'two'
    QUOTE
      P 'quoted'
    CODE info='' |code
  ITEM 'end')");

  // GFM tables: alignment, padding, truncation and escaped pipes.
  CHECK_DUMP("| a | b | c |\n| :-- | :-: | --: |\n| 1 | 2 | 3 |\n| 4 | 5 |", R"(TABLE align=LCR
  TH['a']
  TH['b']
  TH['c']
  TR['1']['2']['3']
  TR['4']['5'][])");
  CHECK_DUMP("| x \\| y |\n| --- |", R"(TABLE align=L
  TH['x | y'])");
  CHECK_DUMP("| **a** | `b` |\n| --- | --- |\n| [x](u) | ~~s~~ |", R"(TABLE align=LL
  TH['a'{B}]
  TH['b'{C}]
  TR['x'<u>]['s'{S}])");
  CHECK_DUMP("intro\n| a | b |\n| --- | --- |\n| 1 | 2 |", R"(P 'intro'
TABLE align=LL
  TH['a']
  TH['b']
  TR['1']['2'])");
  CHECK_DUMP("| a |\n| --- |\n<div>x</div>", R"(TABLE align=L
  TH['a']
P 'x')");

  // Emphasis, strong, strike and their nesting; code spans with backtick runs
  // and an unmatched run that stays literal.
  CHECK_DUMP("**bold *both* end** and *em **strong** em* ~~strike **b**~~ ***all***", R"(P 'bold '{B} 'both'{BI} ' end'{B} ' and ' 'em '{I} 'strong'{BI} ' em'{I} ' ' 'strike '{S} 'b'{BS} ' ' 'all'{BI})");
  CHECK_DUMP("`one` ``a ` b`` `open", R"(P 'one'{C} ' ' 'a ` b'{C} ' `open')");

  // Links and autolinks carry only the target; the view adds the link style.
  CHECK_DUMP("[text](https://example.com \"t\") <https://auto.link/x> [p](a_(b))", R"(P 'text'<https://example.com> ' ' 'https://auto.link/x'<https://auto.link/x> ' ' 'p'<a_(b)>)");

  // Empty or control-only destinations do not become links.
  CHECK_DUMP("[x]() [y](\x01\x02) [z](missing", R"(P 'x y [z](missing')");

  // A standalone image is a block; an inline image is its alt text linked to
  // the source. A missing source makes the alt text plain.
  CHECK_DUMP("![solo](pic.png)\n\n![titled](pic.png \"t\")\n\n<img src=\"other.png\" alt=\"Alt text\">\n\ntext ![inline **b**](i.png) end", R"(IMAGE path='pic.png' alt='solo' link=<pic.png>
IMAGE path='pic.png' alt='titled' link=<pic.png>
IMAGE path='other.png' alt='Alt text' link=<other.png>
P 'text ' 'inline '<i.png> 'b'{B}<i.png> ' end')");
  CHECK_DUMP("![]( )\n\n<img src=\"\" alt=\"plain\">", R"(IMAGE path='' alt=''
IMAGE path='' alt='plain')");

  // Hard breaks are a span whose text is exactly "\n"; a soft break is a
  // space. Both the two-space and backslash forms and <br>/<br/> work.
  CHECK_DUMP("one  \ntwo\\\nthree<br>four<br/>five\nsix", R"(P 'one' '\n' 'two' '\n' 'three' '\n' 'four' '\n' 'five six')");
  CHECK_DUMP("a\nb", R"(P 'a b')");

  // Span attributes carry one validated role class; ids and key=value pairs
  // are consumed but do not reach the model. A malformed list stays literal.
  CHECK_DUMP("[label]{.owner} [**you:**]{.owner} [link](u){.owner}", "P 'label'{.owner} ' ' 'you:'{B.owner} ' ' 'link'{.owner}<u>");
  CHECK_DUMP("[a]{.owner #id key=1} [b]{#id} [c]{.bad name} [d]{.owner", "P 'a'{.owner} ' b [c]{.bad name} [d]{.owner'");
  CHECK_DUMP("<span class=\"owner\">x</span> <span>plain</span>", "P 'x'{.owner} ' plain'");

  // Backslash escapes stop inline syntax; entities decode and an unknown
  // named entity stays literal.
  CHECK_DUMP("\\*not em\\* \\`not code\\` &amp; &lt; &#65; &#x42; &nbsp; &bogus; &;", "P '*not em* `not code` & < A B \xC2\xA0 &bogus; &;'");
  CHECK_DUMP("&#0; &#xD800; &#x110000; &#12345678901234567890;", "P '\xEF\xBF\xBD \xEF\xBF\xBD \xEF\xBF\xBD \xEF\xBF\xBD'");

  // Basic inline HTML maps to attributes, code and breaks; unknown tags are
  // stripped but their content kept.
  CHECK_DUMP("a <b>bold <i>both</i></b> <strong>s</strong> <code>c&amp;d</code> <del>gone</del> <s>x</s> <strike>y</strike> <sub>1</sub><sup>2</sup> <span>keep</span>", R"(P 'a ' 'bold '{B} 'both'{BI} ' ' 's'{B} ' ' 'c&d'{C} ' ' 'gone'{S} ' ' 'x'{S} ' ' 'y'{S} ' 12 keep')");
  CHECK_DUMP("<a href=\"https://x/y\">linked **text**</a> <img src=\"i.png\" alt=\"pic\"> <a>none</a> <a href=\"\">empty</a>", R"(P 'linked '<https://x/y> 'text'{B}<https://x/y> ' ' 'pic'<i.png> ' none empty')");
  CHECK_DUMP("<A HREF=\"https://x/?a=1&amp;b=2\">X</A>", R"(P 'X'<https://x/?a=1&b=2>)");
  CHECK_DUMP("<a href=\"\x01\">x</a> <img src=\"\x02\" alt=\"y\">", R"(P 'x y')");

  // Basic block HTML: paragraphs, headings, quotes, rules, div contents and
  // Markdown inline syntax inside the recognized tags.
  CHECK_DUMP("<p>para **strong**</p>\n\n<h2>Head</h2>\n\n<blockquote>quoted <em>x</em></blockquote>\n\n<hr>\n\n<div>div text</div>", R"(P 'para ' 'strong'{B}
H2 'Head'
QUOTE
  P 'quoted ' 'x'{I}
RULE
P 'div text')");
  CHECK_DUMP("<p>one</p><p>two <b>bold</b></p>", R"(P 'one'
P 'two ' 'bold'{B})");
  CHECK_DUMP("<div>one</div><div>two</div>", R"(P 'one'
P 'two')");
  CHECK_DUMP("<div>one\n\ntwo</div>", R"(P 'one'
P 'two')");
  CHECK_DUMP("<p>\ntext\n</p>\n\n<h1>\nHead\n</h1>", R"(P 'text'
H1 'Head')");
  CHECK_DUMP("<blockquote>a\n\nb</blockquote>", R"(QUOTE
  P 'a'
  P 'b')");

  // HTML lists and tables.
  CHECK_DUMP("<ul><li>one</li><li>two<ul><li>deep</li></ul></li></ul>\n\n<ol><li>a</li></ol>", R"(LIST bullet
  ITEM 'one'
  ITEM 'two'
    LIST bullet
      ITEM 'deep'
LIST ordered start=1
  ITEM 'a')");
  CHECK_DUMP("<ul><li>a</li>\n\n<li>b</li></ul>", R"(LIST bullet
  ITEM 'a'
  ITEM 'b')");
  CHECK_DUMP("<ul><li>one<li>two</ul>", R"(LIST bullet
  ITEM 'one'
  ITEM 'two')");
  CHECK_DUMP("<table><thead><tr><th>Name</th><th>Value</th></tr></thead><tbody><tr><td>a</td><td>1</td></tr><tr><td>b</td><td>2</td></tr></tbody></table>", R"(TABLE align=LL
  TH['Name']
  TH['Value']
  TR['a']['1']
  TR['b']['2'])");
  CHECK_DUMP("<table><tr><td>a</td><td>b</td></tr><tr><td>c</td><td>d</td></tr></table>", R"(TABLE align=LL
  TH['a']
  TH['b']
  TR['c']['d'])");
  CHECK_DUMP("<table><tr><td>a</td></tr><tr><th>h</th></tr></table>", R"(TABLE align=L
  TH['h']
  TR['a'])");
  CHECK_DUMP("<table><tr><th>h1</th><th>h2</th></tr></table>", R"(TABLE align=LL
  TH['h1']
  TH['h2'])");
  CHECK_DUMP("<table><tr><th>**h**</th></tr><tr><td><br>a</td></tr></table>", R"(TABLE align=L
  TH['h'{B}]
  TR['\n' 'a'])");
  CHECK_DUMP("<table><tr><th>h</th></tr>\n\n<tr><td>a</td></tr></table>", R"(TABLE align=L
  TH['h']
  TR['a'])");
  CHECK_DUMP("<table><td>a</td><td>b</td></table>", R"(TABLE align=LL
  TH['a']
  TH['b'])");
  CHECK_DUMP("<table>text</table>", R"(P 'text')");
  CHECK_DUMP("<table></table>after", R"(P 'after')");

  // <details> blocks keep their summary in spans, their open flag and a full
  // Markdown body; nested details and missing summaries are supported.
  CHECK_DUMP("<details>\n<summary>Title</summary>\n\nbody **bold**\n\n- item\n</details>", R"(DETAILS 'Title'
  P 'body ' 'bold'{B}
  LIST bullet
    ITEM 'item')");
  CHECK_DUMP("<details open>\n<summary>Open</summary>\n\ntext\n</details>", R"(DETAILS open 'Open'
  P 'text')");
  CHECK_DUMP("<details class=\"owner\"><summary>Summary</summary>body</details>", R"(DETAILS class=owner 'Summary'
  P 'body')");
  CHECK_DUMP("<details><summary>**Bold** <code>x</code></summary></details>", "DETAILS 'Bold'{B} ' ' 'x'{C}");
  CHECK_DUMP("<details><summary>Not</summary><details><summary>Inner</summary>in</details></details>", R"(DETAILS 'Not'
  DETAILS 'Inner'
    P 'in')");
  CHECK_DUMP("<details><summary>Outer</summary>\n\n<details><summary>Inner</summary>\n\nin\n\n</details>\n\n</details>", R"(DETAILS 'Outer'
  DETAILS 'Inner'
    P 'in')");
  CHECK_DUMP("<details><details><summary>Inner</summary>in</details></details>", R"(DETAILS
  DETAILS 'Inner'
    P 'in')");
  CHECK_DUMP("<details><summary>No body</summary></details>", "DETAILS 'No body'");
  CHECK_DUMP("<details>body</details>", R"(DETAILS
  P 'body')");
  CHECK_DUMP("<details open=\"yes\"><summary>Attr</summary></details>", "DETAILS open 'Attr'");
  CHECK_DUMP("<details>\n<summary>S</summary>\nbody\n\nnext", R"(DETAILS 'S'
  P 'body'
P 'next')");

  // HTML <pre> keeps its literal lines.
  CHECK_DUMP("<pre><code>int a;\nint b;\n</code></pre>\n\n<pre>raw &amp; line</pre>", R"(CODE info='' |int a; |int b;
CODE info='' |raw & line)");
  CHECK_DUMP("<pre>\n\nline\n\n</pre>", R"(CODE info='' | |line)");

  // script, style and comments are dropped with their content.
  CHECK_DUMP("before<!-- hidden -->after\n\n<script>bad()</script>\n\n<style>.x{}</style>\n\n<!-- block\ncomment -->\n\nend", R"(P 'beforeafter'
P 'end')");
  CHECK_DUMP("a<script>x <b> y</script>b <style>p{}</style>c", R"(P 'ab c')");

  // Unmatched delimiters and unclosed tags stay literal; unclosed block tags
  // keep their text without swallowing the following paragraph.
  CHECK_DUMP("**bold and *em", R"(P '**bold and *em')");
  CHECK_DUMP("<b>open <a href=\"x\">link", R"(P '<b>open <a href="x">link')");
  CHECK_DUMP("<b\n\n< not a tag\n\n<b>x", R"(P '<b'
P '< not a tag'
P '<b>x')");
  CHECK_DUMP("<div>first\n\nsecond", R"(P 'first'
P 'second')");

  // Unknown block tags are stripped and their content kept.
  CHECK_DUMP("<section>keep **me**</section>\n\n<foo>bar</foo>", R"(P 'keep ' 'me'{B}
P 'bar')");

  // CRLF input and UTF-8 bytes pass through without being split.
  CHECK_DUMP("a\r\n\r\nb", R"(P 'a'
P 'b')");
  CHECK_DUMP("a  ", R"(P 'a')");
  CHECK_DUMP("h\xC3\xA9llo \xE2\x80\x94 \xE4\xB8\x96\xE7\x95\x8C **\xC3\xA9**", "P 'h\xC3\xA9llo \xE2\x80\x94 \xE4\xB8\x96\xE7\x95\x8C ' '\xC3\xA9'{B}");

  // Fenced divs are a Pandoc extension: a non-empty info string opens, a bare
  // colon run of the opening length closes, and the class comes from a bare
  // name or an attribute list. A nested div uses a longer fence.
  CHECK_DUMP("::: owner\nhello **you**\n:::", R"(DIV class=owner
  P 'hello ' 'you'{B})");
  CHECK_DUMP("::: {.assistant}\nfirst\n\n> quote\n:::", R"(DIV class=assistant
  P 'first'
  QUOTE
    P 'quote')");
  CHECK_DUMP(":::: outer\n::: inner\nx\n:::\n::::", R"(DIV class=outer
  DIV class=inner
    P 'x')");
  CHECK_DUMP("before\n::: owner\nafter", R"(P 'before'
DIV class=owner
  P 'after')");
  CHECK_DUMP(":::\n\ntext", R"(P ':::'
P 'text')");

  // GitHub callouts: only the five kinds are consumed from a quote's first
  // line; an unknown marker stays literal text.
  CHECK_DUMP("> [!NOTE]\n> body **bold**", R"(QUOTE callout=NOTE
  P 'body ' 'bold'{B})");
  CHECK_DUMP("> [!warning]", R"(QUOTE callout=WARNING)");
  CHECK_DUMP("> [!FOO]\n> body", R"(QUOTE
  P '[!FOO] body')");
  CHECK_DUMP("> [!NOTE] title\n> body", R"(QUOTE
  P '[!NOTE] title body')");

  // Setext headings and indented code are outside the subset: the first is a
  // paragraph then a rule, the second is a paragraph.
  CHECK_DUMP("Title\n---\n\n    indented code", R"(P 'Title'
RULE
P 'indented code')");

  // The model's flags stay literal: a link span carries the target but no
  // underline, a break span is exactly "\n", and inline code sets `code`.
  auto semantics = md::parse("[a](u)  \nb `c`");
  CHECK(semantics.blocks.size() == 1);
  auto const &semantic_spans = semantics.blocks.front().spans;
  CHECK(semantic_spans.size() == 4);
  CHECK(semantic_spans[0].link);
  CHECK(semantic_spans[0].link->get_uri() == "u");
  CHECK(not(semantic_spans[0].attributes & Attribute::UNDERLINE));
  CHECK(not(semantic_spans[0].attributes & Attribute::BOLD));
  CHECK(semantic_spans[1].text == "\n");
  CHECK(semantic_spans[1].attributes == Attributes::NONE);
  CHECK(semantic_spans[2].text == "b ");
  CHECK(semantic_spans[3].code);
  CHECK(semantic_spans[3].text == "c");

  auto table_model = md::parse("| a | b |\n| :-: | --: |\n| 1 |");
  CHECK(table_model.blocks.size() == 1);
  auto const &table = table_model.blocks.front().table;
  CHECK(table.alignments.size() == 2);
  CHECK(table.alignments[0] == md::Alignment::CENTER);
  CHECK(table.alignments[1] == md::Alignment::RIGHT);
  CHECK(table.header.size() == 2);
  CHECK(table.rows.size() == 1);
  CHECK(table.rows[0].size() == 2);
  CHECK(table.rows[0][1].empty());

  auto image_model = md::parse("![a](p.png)");
  CHECK(image_model.blocks.size() == 1);
  CHECK(image_model.blocks.front().kind == md::Block::Kind::IMAGE);
  CHECK(image_model.blocks.front().image_link);
  CHECK(image_model.blocks.front().image_link->get_uri() == "p.png");

  auto task_model = md::parse("- [x] done");
  CHECK(task_model.blocks.front().children.front().task);
  CHECK(task_model.blocks.front().children.front().checked);

  auto class_model = md::parse("[x]{.owner}");
  CHECK(class_model.blocks.front().spans.front().style_class == "owner");
  auto callout_model = md::parse("> [!CAUTION]\n> careful");
  CHECK(callout_model.blocks.front().kind == md::Block::Kind::QUOTE);
  CHECK(callout_model.blocks.front().callout == "CAUTION");
  auto div_model = md::parse("::: owner\nx\n:::");
  CHECK(div_model.blocks.front().kind == md::Block::Kind::DIV);
  CHECK(div_model.blocks.front().style_class == "owner");
  auto details_model = md::parse("<details open><summary>Sum</summary>\n\nbody\n</details>");
  CHECK(details_model.blocks.front().kind == md::Block::Kind::DETAILS);
  CHECK(details_model.blocks.front().open);
  CHECK(spans_dump(details_model.blocks.front().spans) == "'Sum'");
  CHECK(details_model.blocks.front().children.size() == 1);

  // A stream parser replaces one details body in place; the source stays as
  // written and a missing block is rejected.
  md::StreamParser details_parser;
  details_parser.reset("<div class=\"role\">\n<details><summary>Lazy</summary></details>\n</div>\n\n<details><summary>Top</summary></details>");
  auto const *nested_details = &details_parser.get_blocks().front().children.front();
  CHECK(nested_details->kind == md::Block::Kind::DETAILS);
  CHECK(details_parser.set_details_body(nested_details, "loaded **text**\n\n- item"));
  CHECK(block_dump(*nested_details, 0) == R"(DETAILS 'Lazy'
  P 'loaded ' 'text'{B}
  LIST bullet
    ITEM 'item')");
  CHECK(details_parser.get_source().find("loaded") == std::string::npos);
  auto const *top_details = &details_parser.get_blocks().back();
  CHECK(details_parser.set_details_body(top_details, ""));
  CHECK(top_details->children.empty());
  auto missing_details = md::Block { };
  missing_details.kind = md::Block::Kind::DETAILS;
  CHECK(not details_parser.set_details_body(&missing_details, "x"));

  // Deep nesting is capped instead of overflowing the stack; the content of
  // the innermost level survives as text.
  auto quotes = md::parse(repeat("> ", 200) + "deep");
  CHECK(quotes.blocks.size() == 1);
  auto quote_depth = 0;
  auto const *quote = &quotes.blocks.front();
  while (quote->kind == md::Block::Kind::QUOTE and not quote->children.empty()) {
    ++quote_depth;
    quote = &quote->children.front();
  }
  CHECK(quote_depth <= 64);
  CHECK(quote->kind == md::Block::Kind::PARAGRAPH);
  CHECK(spans_dump(quote->spans).find("deep") != std::string::npos);

  auto lists = md::parse(repeat("- ", 200) + "deep");
  CHECK(not lists.blocks.empty());
  CHECK(lists.blocks.front().kind == md::Block::Kind::LIST);
  CHECK(dump(repeat("- ", 200) + "deep").find("deep") != std::string::npos);

  auto html = md::parse(repeat("<div>", 200) + "deep");
  CHECK(html.blocks.size() == 1);
  CHECK(html.blocks.front().kind == md::Block::Kind::PARAGRAPH);
  CHECK(spans_dump(html.blocks.front().spans).find("deep") != std::string::npos);

  auto emphasis = md::parse(repeat("**", 100) + "deep" + repeat("**", 100));
  CHECK(not emphasis.blocks.empty());
  CHECK(dump(repeat("**", 100) + "deep" + repeat("**", 100)).find("deep") != std::string::npos);

  // ---- the incremental parser matches a one-shot parse ----
  auto corpus = std::string {
      "# Heading\n\n"
      "A paragraph with **bold** and [a link](https://example.com).\n"
      "A wrapped second line.\n\n"
      "```cpp\nint one = 1;\nint two = 2;\n```\n\n"
      "| left | right |\n| :--- | ---: |\n| 1 | 2 |\n| 3 | 4 |\n\n"
      "- item one\n"
      "- item two\n\n"
      "  continued under a blank line\n\n"
      "> quoted **line**\n> second quote line\n\n"
      "::: owner\nrole **text**\n:::\n\n"
      "> [!TIP]\n> streamed callout\n\n"
      "<div>an html block</div>\n\n"
      "<details>\n<summary>Fold</summary>\n\nfolded **body**\n\n</details>\n\n"
      "![alt](image.bmp)\n\n"
      "---\n\n"
      "tail without a newline" };
  auto expected = dump(corpus);
  for (auto chunk : { std::size_t { 1 }, std::size_t { 2 }, std::size_t { 3 }, std::size_t { 7 }, std::size_t { 64 }, std::size_t { 4096 } }) {
    md::StreamParser parser;
    for (auto at = std::size_t { 0 }; at < corpus.size(); at += chunk) {
      parser.append(std::string_view(corpus).substr(at, chunk));
    }
    parser.finish();
    CHECK(blocks_dump(parser.get_blocks(), parser.get_blocks().size()) == expected);
    CHECK(parser.get_stable_block_count() == parser.get_blocks().size());
    CHECK(parser.get_source() == corpus);
  }

  // CRLF input split inside the sequence parses the same as the one-shot path.
  auto crlf = std::string { "# One\r\n\r\nText **bold**.\r\n\r\n- a\r\n- b\r\n" };
  md::StreamParser crlf_parser;
  crlf_parser.append(std::string_view(crlf).substr(0, 7)); // inside the first line's \r\n
  crlf_parser.append(std::string_view(crlf).substr(7));
  crlf_parser.finish();
  CHECK(blocks_dump(crlf_parser.get_blocks(), crlf_parser.get_blocks().size()) == dump(crlf));

  // An HTML fragment that emits no block must not move the stream checkpoint
  // past the paragraph before it.
  auto empty_html = std::string { "paragraph\n<div></div>\nafter\n" };
  md::StreamParser html_parser;
  html_parser.append(empty_html.substr(0, 9)); // inside the first line
  html_parser.append(empty_html.substr(9));
  html_parser.finish();
  CHECK(blocks_dump(html_parser.get_blocks(), html_parser.get_blocks().size()) == dump(empty_html));

  // A partial line waits for its newline.
  md::StreamParser partial;
  partial.append("hello");
  CHECK(partial.get_blocks().empty());
  partial.append(" world\n");
  CHECK(partial.get_blocks().size() == 1);
  CHECK(partial.get_blocks().front().kind == md::Block::Kind::PARAGRAPH);
  CHECK(partial.get_stable_block_count() == 0); // still extendable
  partial.finish();
  CHECK(partial.get_stable_block_count() == 1);
  CHECK(spans_dump(partial.get_blocks().front().spans).find("hello world") != std::string::npos);

  // A block becomes stable only once it can no longer change, and then keeps
  // the exact content of the final document's prefix.
  auto final_document = md::parse(corpus);
  md::StreamParser growing;
  for (auto at = std::size_t { 0 }; at < corpus.size(); at += 5) {
    growing.append(std::string_view(corpus).substr(at, 5));
    auto stable = growing.get_stable_block_count();
    CHECK(stable <= growing.get_blocks().size());
    CHECK(blocks_dump(growing.get_blocks(), stable) == blocks_dump(final_document.blocks, stable));
  }
  growing.finish();
  CHECK(blocks_dump(growing.get_blocks(), growing.get_blocks().size()) == expected);

  // ---- replacing a top-level block keeps earlier blocks and reparses on ----
  {
    md::StreamParser replacer;
    replacer.reset("# One\n\nfirst\n\nsecond\n");
    CHECK(replacer.get_blocks().size() == 3);
    auto const *kept = &replacer.get_blocks().front();
    CHECK(not replacer.replace_block(9, "missing"));
    CHECK(replacer.replace_block(1, "replaced **one**\n\nand another"));
    CHECK(replacer.get_blocks().size() == 4);
    CHECK(&replacer.get_blocks().front() == kept);
    CHECK(replacer.get_source() == "# One\n\nreplaced **one**\n\nand another\n\nsecond\n");
    CHECK(blocks_dump(replacer.get_blocks(), replacer.get_blocks().size()) == dump(replacer.get_source()));
  }

  // Replacing the streamed tail keeps committed blocks and replaces the open
  // suffix (including a pending partial line).
  {
    md::StreamParser tail;
    tail.append("intro\n\nfirst\n\npartial");
    CHECK(tail.get_stable_block_count() == 1);
    CHECK(tail.get_blocks().size() == 2);
    auto const *stable = &tail.get_blocks().front();
    tail.replace_tail("replacement\n\nsecond");
    CHECK(tail.get_blocks().size() == 3);
    CHECK(&tail.get_blocks().front() == stable);
    CHECK(tail.get_source() == "intro\n\nreplacement\n\nsecond");
    CHECK(blocks_dump(tail.get_blocks(), tail.get_blocks().size()) == dump(tail.get_source()));
    tail.append("\n\nmore\n");
    tail.finish();
    CHECK(tail.get_blocks().size() == 4);
    CHECK(blocks_dump(tail.get_blocks(), tail.get_blocks().size()) == dump(tail.get_source()));
  }
}
