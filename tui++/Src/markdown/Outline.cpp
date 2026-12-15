#include <tui++/markdown/Outline.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <utility>

namespace tui::markdown {

namespace {

constexpr auto TITLE_LIMIT = std::size_t { 120 };

// One line, trimmed and with runs of whitespace collapsed, so a tree row reads
// as a label. A title longer than the limit is cut at a UTF-8 boundary.
std::string collapse(std::string_view text) {
  auto result = std::string { };
  auto pending_space = false;
  for (auto c : text) {
    if (std::isspace(static_cast<unsigned char>(c))) {
      pending_space = not result.empty();
      continue;
    }
    if (pending_space) {
      result += ' ';
      pending_space = false;
    }
    result += c;
  }
  if (result.size() > TITLE_LIMIT) {
    result.resize(TITLE_LIMIT);
    while (not result.empty() and (static_cast<unsigned char>(result.back()) & 0xC0) == 0x80) {
      result.pop_back();
    }
    if (not result.empty() and (static_cast<unsigned char>(result.back()) & 0x80)) {
      result.pop_back();
    }
    result += "...";
  }
  return result;
}

std::string spans_title(std::vector<Span> const &spans) {
  auto text = std::string { };
  for (auto const &span : spans) {
    if (span.text == "\n") {
      text += ' ';
    } else {
      text += span.text;
    }
  }
  return collapse(text);
}

std::string block_title(Block const &block) {
  switch (block.kind) {
    case Block::Kind::HEADING:
    case Block::Kind::PARAGRAPH:
    case Block::Kind::ITEM:
      return spans_title(block.spans);
    case Block::Kind::CODE:
      if (not block.info.empty()) {
        return collapse(block.info);
      }
      return block.code_lines.empty() ? std::string { } : collapse(block.code_lines.front());
    case Block::Kind::TABLE:
      return block.table.header.empty() ? std::string { } : spans_title(block.table.header.front());
    case Block::Kind::IMAGE:
      return collapse(block.image_alt.empty() ? block.image_path : block.image_alt);
    case Block::Kind::QUOTE:
      return collapse(block.callout);
    case Block::Kind::DIV:
      return collapse(block.style_class);
    case Block::Kind::DETAILS:
      if (not block.spans.empty()) {
        return spans_title(block.spans);
      }
      return collapse(block.style_class);
    case Block::Kind::LIST:
    case Block::Kind::RULE:
      return { };
  }
  return { };
}

OutlineKind outline_kind(Block::Kind kind) {
  switch (kind) {
    case Block::Kind::HEADING:
      return OutlineKind::SECTION;
    case Block::Kind::PARAGRAPH:
      return OutlineKind::PARAGRAPH;
    case Block::Kind::CODE:
      return OutlineKind::CODE;
    case Block::Kind::QUOTE:
      return OutlineKind::QUOTE;
    case Block::Kind::LIST:
      return OutlineKind::LIST;
    case Block::Kind::ITEM:
      return OutlineKind::ITEM;
    case Block::Kind::RULE:
      return OutlineKind::RULE;
    case Block::Kind::TABLE:
      return OutlineKind::TABLE;
    case Block::Kind::IMAGE:
      return OutlineKind::IMAGE;
    case Block::Kind::DIV:
      return OutlineKind::DIV;
    case Block::Kind::DETAILS:
      return OutlineKind::DETAILS;
  }
  return OutlineKind::PARAGRAPH;
}

using Pointers = std::vector<Block const *>;

Pointers child_pointers(Block const &block) {
  if (block.kind != Block::Kind::QUOTE and block.kind != Block::Kind::LIST and block.kind != Block::Kind::ITEM and
      block.kind != Block::Kind::DIV and block.kind != Block::Kind::DETAILS) {
    return { };
  }
  auto pointers = Pointers { };
  pointers.reserve(block.children.size());
  for (auto const &child : block.children) {
    pointers.push_back(&child);
  }
  return pointers;
}

void build_children(Pointers const &blocks, std::vector<OutlineNode> &out);

OutlineNode make_node(Block const &block, Pointers const &children) {
  auto node = OutlineNode { };
  node.kind = outline_kind(block.kind);
  node.block = &block;
  node.title = block_title(block);
  node.level = block.level;
  if (not children.empty()) {
    build_children(children, node.children);
  }
  return node;
}

// The list a section path points into. The path holds child indices, not
// pointers, because appending to a vector reallocates the nodes and would
// dangle a pointer into it.
std::vector<OutlineNode> &list_at(std::vector<OutlineNode> &roots, std::vector<std::size_t> const &path) {
  auto list = &roots;
  for (auto index : path) {
    list = &(*list)[index].children;
  }
  return *list;
}

void build_children(Pointers const &blocks, std::vector<OutlineNode> &out) {
  struct OpenSection {
    int level;
    std::vector<std::size_t> path;
  };
  auto open = std::vector<OpenSection> { };
  for (auto const *block : blocks) {
    auto parent = open.empty() ? std::vector<std::size_t> { } : open.back().path;
    auto &list = list_at(out, parent);
    if (block->kind == Block::Kind::HEADING) {
      while (not open.empty() and open.back().level >= block->level) {
        open.pop_back();
      }
      parent = open.empty() ? std::vector<std::size_t> { } : open.back().path;
      auto &section_list = list_at(out, parent);
      auto path = parent;
      path.push_back(section_list.size());
      section_list.push_back(make_node(*block, { }));
      open.push_back(OpenSection { block->level, std::move(path) });
      continue;
    }
    list.push_back(make_node(*block, child_pointers(*block)));
  }
}

Outline build(Pointers const &blocks) {
  auto outline = Outline { };
  build_children(blocks, outline.children);
  return outline;
}

}

Outline build_outline(std::vector<Block> const &blocks) {
  auto pointers = Pointers { };
  pointers.reserve(blocks.size());
  for (auto const &block : blocks) {
    pointers.push_back(&block);
  }
  return build(pointers);
}

Outline build_outline(std::deque<Block> const &blocks) {
  auto pointers = Pointers { };
  pointers.reserve(blocks.size());
  for (auto const &block : blocks) {
    pointers.push_back(&block);
  }
  return build(pointers);
}

}
