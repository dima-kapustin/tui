#pragma once

#include <tui++/Attributes.h>
#include <tui++/Hyperlink.h>

#include <memory>
#include <cstddef>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace tui::markdown {

enum class Alignment { LEFT, CENTER, RIGHT };

// One run of text and the inline styling the view paints over it. A link span
// carries its target here; the view supplies the link color and underline. A
// class span (`[text]{.owner}`) carries the name the theme resolves; the
// parser validates it as ASCII letters, digits, '-' and '_'.
struct Span {
  std::string text;
  Attributes attributes = Attributes::NONE; // BOLD, ITALIC, CROSSED_OUT
  bool code = false;                        // inline code span
  std::shared_ptr<Hyperlink const> link;    // non-null for a link target
  std::string style_class;                  // role/class from span attributes
};

// A GFM pipe table: one alignment per column, header cells and body rows.
struct Table {
  std::vector<Alignment> alignments;                // one per column
  std::vector<std::vector<Span>> header;            // one cell per column
  std::vector<std::vector<std::vector<Span>>> rows; // row -> column -> spans
};

// One document node. Kind selects the populated fields:
//   - PARAGRAPH and HEADING carry `spans`; HEADING also `level`.
//   - CODE carries `info` and `code_lines`, one line per entry.
//   - QUOTE carries `children`; a first `[!KIND]` line sets `callout`.
//   - DIV carries `children` and the fenced-div `style_class`.
//   - DETAILS carries the `<summary>` in `spans`, its body in `children` and
//     the initial expanded state in `open`.
//   - LIST carries `ordered`/`start` and ITEM children.
//   - ITEM carries `task`/`checked`, its first paragraph in `spans` and its
//     further blocks in `children`.
//   - RULE is a thematic break; TABLE carries `table`.
//   - IMAGE carries the raw source, the alt text and a link to the source.
// A QUOTE, HEADING, PARAGRAPH or ITEM may also carry `style_class` from HTML
// `class=`; the view treats it like a fenced-div class.
struct Block {
  enum class Kind { PARAGRAPH, HEADING, CODE, QUOTE, LIST, ITEM, RULE, TABLE, IMAGE, DIV, DETAILS };
  Kind kind = Kind::PARAGRAPH;
  int level = 0;                               // heading 1..6
  bool ordered = false;                        // LIST
  int start = 1;                               // LIST ordered start
  bool task = false;                           // ITEM task-list item
  bool checked = false;                        // ITEM task checked
  bool open = false;                           // DETAILS initially expanded
  std::string info;                            // CODE fence info string
  std::vector<std::string> code_lines;         // CODE, without trailing newlines
  std::vector<Span> spans;                     // PARAGRAPH, HEADING, ITEM first paragraph, DETAILS summary
  std::vector<Block> children;                 // QUOTE/DIV/DETAILS contents; LIST items; ITEM nested blocks
  Table table;                                 // TABLE
  std::string image_path;                      // IMAGE source
  std::string image_alt;                       // IMAGE alt text
  std::shared_ptr<Hyperlink const> image_link; // IMAGE optional link (same as source)
  std::string style_class;                     // role/class the theme resolves
  std::string callout;                         // QUOTE: NOTE, TIP, IMPORTANT, WARNING, CAUTION
};

struct Document {
  std::vector<Block> blocks;
};

// Parses the supported CommonMark/GFM subset and basic HTML into block nodes,
// plus Pandoc fenced divs (`::: owner`), span attributes (`[text]{.owner}`) and
// the five GitHub callout markers (`> [!NOTE]`). A hard break is a span whose
// text is exactly "\n"; an inline image is its alt text linked to the source.
// Never throws; unsupported input stays literal.
Document parse(std::string_view markdown);

// Incremental parser for a streamed document: bytes are appended as they
// arrive and only complete lines are parsed, so a partial line waits for
// finish() (or the append that completes it).
//
// The last top-level block is re-parsed when later lines extend it; every
// earlier block is final. Final blocks live in stable storage, so their
// addresses never change while the document grows: a view can keep per-block
// state (a Table child) across appends.
class StreamParser {
public:
  // Replaces the document with `source`, parsed in full.
  void reset(std::string source = { });

  // Appends bytes. Complete lines are parsed immediately; the trailing
  // partial line is held until finish().
  void append(std::string_view bytes);

  // Parses the trailing unterminated line and makes every block final.
  void finish();

  // Replaces the top-level block at `index` with `markdown`, which may contain
  // several blocks. Earlier blocks keep their addresses; the replacement and
  // the following source are reparsed as final blocks. False when the index
  // is out of range.
  bool replace_block(std::size_t index, std::string_view markdown);

  // Replaces the last top-level block (or the whole source when there are no
  // blocks) with `markdown` and reparses it as final blocks.
  void replace_tail(std::string_view markdown);

  // Replaces the body of `details` (a DETAILS block in the parsed document)
  // with blocks parsed from `markdown`. The source string stays unchanged, so
  // a later reparse of the containing block drops the replacement. Returns
  // false when the block is not part of the document.
  bool set_details_body(Block const *details, std::string_view markdown);

  std::string const &get_source() const {
    return this->source;
  }

  std::deque<Block> const &get_blocks() const {
    return this->blocks;
  }

  // The number of leading blocks that will never change again.
  std::size_t get_stable_block_count() const {
    return this->stable_blocks;
  }

  // Increments whenever an append or finish changed the parsed document.
  std::size_t get_revision() const {
    return this->revision;
  }

private:
  struct BlockSpan {
    std::size_t begin = 0;
    std::size_t end = 0;
  };

  void parse_tail(bool final);
  void replace_range(std::size_t keep_blocks, std::size_t begin, std::size_t end, std::string_view markdown);

  std::string source;
  std::string pending;
  std::size_t pending_start = 0;
  std::vector<std::string> tail_lines;
  std::vector<std::size_t> tail_line_offsets;
  std::deque<Block> blocks;
  std::vector<BlockSpan> block_spans;
  std::size_t stable_blocks = 0;
  std::size_t revision = 0;
};

}
