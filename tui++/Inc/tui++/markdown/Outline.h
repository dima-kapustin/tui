#pragma once

#include <tui++/markdown/Markdown.h>

#include <deque>
#include <string>
#include <vector>

namespace tui::markdown {

// The kind of a document outline node. SECTION is a heading together with the
// blocks that follow it until the next heading of the same or a higher level;
// the other kinds mirror the parser's block kinds.
enum class OutlineKind {
  SECTION,
  PARAGRAPH,
  CODE,
  QUOTE,
  LIST,
  ITEM,
  RULE,
  TABLE,
  IMAGE,
  DIV,
  DETAILS
};

// One node of the full document hierarchy. `block` points into the parsed
// document, so the outline shares the parser's lifetime rules: a stream append
// re-parses the open tail and invalidates the nodes built from it.
struct OutlineNode {
  OutlineKind kind = OutlineKind::PARAGRAPH;
  Block const *block = nullptr;
  std::string title;
  int level = 0;
  std::vector<OutlineNode> children;
};

// The document's roots. A block before the first heading is a root; headings
// nest by level, and quotes, fenced divs, lists and items keep their children.
struct Outline {
  std::vector<OutlineNode> children;
};

// Builds the full hierarchy in one pass. This is opt-in: parse() and the view
// work on the flat block list, and nothing is built unless this is called.
Outline build_outline(std::vector<Block> const &blocks);
Outline build_outline(std::deque<Block> const &blocks);

}
