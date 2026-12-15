// Exercises the opt-in full hierarchy: heading sections nest by level, the
// blocks before the first heading are roots, and quote/list/item children keep
// their shape. The flat parser document is unchanged.
#include <tui++/markdown/Markdown.h>
#include <tui++/markdown/Outline.h>

#include <cassert>
#include <cstdio>
#include <string>

namespace md = tui::markdown;

namespace {

void test_sections() {
  auto document = md::parse(
      "intro\n\n"
      "# One\n\n"
      "one text\n\n"
      "## Two\n\n"
      "two text\n\n"
      "### Three\n\n"
      "three text\n\n"
      "## Four\n\n"
      "four text\n\n"
      "# Five\n\n"
      "five text\n");
  auto outline = md::build_outline(document.blocks);

  // `intro` precedes the first heading, so it is a root of its own.
  assert(outline.children.size() == 3);
  assert(outline.children[0].kind == md::OutlineKind::PARAGRAPH);
  assert(outline.children[0].title == "intro");
  assert(outline.children[1].kind == md::OutlineKind::SECTION);
  assert(outline.children[1].title == "One");
  assert(outline.children[1].level == 1);
  assert(outline.children[2].kind == md::OutlineKind::SECTION);
  assert(outline.children[2].title == "Five");

  // H2 and H3 nest under One; H2 (Four) closes H3.
  auto const &one = outline.children[1];
  assert(one.children.size() == 3);
  assert(one.children[0].kind == md::OutlineKind::PARAGRAPH);
  assert(one.children[0].title == "one text");
  assert(one.children[1].kind == md::OutlineKind::SECTION);
  assert(one.children[1].title == "Two");
  assert(one.children[2].kind == md::OutlineKind::SECTION);
  assert(one.children[2].title == "Four");
  assert(one.children[2].children.size() == 1);
  assert(one.children[2].children[0].title == "four text");

  // Two owns Three and its text.
  auto const &two = one.children[1];
  assert(two.children.size() == 2);
  assert(two.children[0].title == "two text");
  assert(two.children[1].kind == md::OutlineKind::SECTION);
  assert(two.children[1].title == "Three");
  assert(two.children[1].children.size() == 1);
  assert(two.children[1].children[0].title == "three text");

  // Every node points into the parsed document, not at a copy.
  assert(outline.children[1].block == &document.blocks[1]);
  assert(one.children[1].block == &document.blocks[3]);
}

void test_containers() {
  auto document = md::parse(
      "# Lists\n\n"
      "- item one\n"
      "- item two\n"
      "  - nested\n\n"
      "> quoted line\n"
      ">\n"
      "> - quoted item\n\n"
      "| H |\n| --- |\n| C |\n\n"
      "![alt text](missing.png)\n");
  auto outline = md::build_outline(document.blocks);
  assert(outline.children.size() == 1);
  auto const &section = outline.children[0];

  // The list keeps its items and their nested blocks.
  assert(section.children[0].kind == md::OutlineKind::LIST);
  auto const &list = section.children[0];
  assert(list.children.size() == 2);
  assert(list.children[0].kind == md::OutlineKind::ITEM);
  assert(list.children[0].title == "item one");
  assert(list.children[1].title == "item two");
  assert(list.children[1].children.size() == 1);
  assert(list.children[1].children[0].kind == md::OutlineKind::LIST);

  // A quote keeps its children, including a bullet list inside it.
  assert(section.children[1].kind == md::OutlineKind::QUOTE);
  auto const &quote = section.children[1];
  assert(quote.children.size() >= 2);
  assert(quote.children[0].kind == md::OutlineKind::PARAGRAPH);
  assert(quote.children[0].title == "quoted line");
  assert(quote.children[1].kind == md::OutlineKind::LIST);
  assert(quote.children[1].children[0].title == "quoted item");

  // Leaves keep a readable title: a table's first header cell, an image's alt.
  assert(section.children[2].kind == md::OutlineKind::TABLE);
  assert(section.children[2].title == "H");
  assert(section.children[3].kind == md::OutlineKind::IMAGE);
  assert(section.children[3].title == "alt text");

  // A fenced role block keeps its children and is titled by its class; a
  // callout quote is titled by its kind.
  auto roles = md::parse("::: owner\n> [!TIP]\n> body\n:::");
  auto role_outline = md::build_outline(roles.blocks);
  assert(role_outline.children.size() == 1);
  assert(role_outline.children[0].kind == md::OutlineKind::DIV);
  assert(role_outline.children[0].title == "owner");
  assert(role_outline.children[0].children.size() == 1);
  assert(role_outline.children[0].children[0].kind == md::OutlineKind::QUOTE);
  assert(role_outline.children[0].children[0].title == "TIP");
  assert(role_outline.children[0].children[0].children[0].title == "body");

  // A details block is titled by its summary and keeps its body children.
  auto fold = md::parse("<details open class=\"owner\"><summary>More</summary>\n\ntext\n\n</details>");
  auto fold_outline = md::build_outline(fold.blocks);
  assert(fold_outline.children.size() == 1);
  assert(fold_outline.children[0].kind == md::OutlineKind::DETAILS);
  assert(fold_outline.children[0].title == "More");
  assert(fold_outline.children[0].children.size() == 1);
  assert(fold_outline.children[0].children[0].kind == md::OutlineKind::PARAGRAPH);
  assert(fold_outline.children[0].children[0].title == "text");
}

void test_empty() {
  auto document = md::parse("");
  auto outline = md::build_outline(document.blocks);
  assert(outline.children.empty());
}

}

void test_MarkdownOutline() {
  std::fprintf(stderr, "test_MarkdownOutline: sections, containers and titles\n");
  test_sections();
  test_containers();
  test_empty();
}
