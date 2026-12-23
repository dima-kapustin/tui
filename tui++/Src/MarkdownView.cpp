#include <tui++/MarkdownView.h>

#include <tui++/Border.h>
#include <tui++/BusyIndicator.h>
#include <tui++/MarkdownPopupMenu.h>
#include <tui++/Clipboard.h>
#include <tui++/Graphics.h>
#include <tui++/Image.h>
#include <tui++/Insets.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/Table.h>
#include <tui++/TextMetrics.h>

#include <tui++/Viewport.h>
#include <tui++/Window.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/MarkdownViewUI.h>
#include <tui++/lookandfeel/TableUI.h>
#include <tui++/syntax/Syntax.h>

#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/TableCellRenderer.h>
#include <tui++/table/TableModel.h>
#include <tui++/table/TableSelectionModel.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <tui++/terminal/Terminal.h>

#include <tui++/util/utf-8.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tui {

// The framework dispatches keys to windows, not to the focus owner, so the
// view registers a forwarder on its owning window while it is displayable.
// It stays in the tui namespace, not a nested one, so the friend declaration
// in the header names this class.
class MarkdownViewKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<MarkdownView> view;

public:
  explicit MarkdownViewKeyForwarder(std::weak_ptr<MarkdownView> const &view) :
      view(view) {
  }

  void key_pressed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto view = this->view.lock(); view and KeyboardFocusManager::single->get_focus_owner() == view) {
        view->on_key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto view = this->view.lock(); view and KeyboardFocusManager::single->get_focus_owner() == view) {
        view->on_key_typed(e);
      }
    }
  }
};

// A Component does not receive MOUSE_DRAG itself: the window dispatcher
// retargets drags to the press target for screen listeners. MarkdownView
// follows the text components' pattern and registers this observer for the
// duration of one press.
class MarkdownViewDragObserver final: public EventListener<Event>, public std::enable_shared_from_this<MarkdownViewDragObserver> {
  std::weak_ptr<MarkdownView> view;

public:
  explicit MarkdownViewDragObserver(std::weak_ptr<MarkdownView> const &view) :
      view(view) {
  }

  void event_dispatched(Event &e) override {
    if (auto view = this->view.lock()) {
      auto from_view = std::dynamic_pointer_cast<Component>(e.source) == view;
      if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
        if (from_view) {
          auto &mouse = static_cast<MouseDragEvent&>(e);
          view->on_mouse_drag(mouse.x, mouse.y);
        }
      } else if (e.id == MousePressEvent::MOUSE_RELEASED and from_view) {
        view->on_mouse_release();
        view->unregister_drag_observer();
      }
      return;
    }
    screen.remove_listener(shared_from_this());
  }
};

namespace {

std::string glyph(Char const &c) {
  return std::string(std::string_view(c));
}

std::string disclosure_marker(bool collapsed) {
  return glyph(collapsed ? Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK : Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK) + ' ';
}


std::string span_text(std::vector<markdown::Span> const &spans) {
  auto text = std::string { };
  for (auto const &span : spans) {
    text += span.text;
  }
  return text;
}

// A heading title or table title is one plain line; a hard break becomes a
// space so the flattened text never carries a newline.
std::string flattened(std::vector<markdown::Span> const &spans) {
  auto text = span_text(spans);
  for (auto &c : text) {
    if (c == '\n') {
      c = ' ';
    }
  }
  return text;
}

// A code line is painted verbatim (it is not wrapped like prose), so the
// control characters wrap() would expand have to be handled here: a tab has
// no cell of its own -- printed as itself it moves the terminal's cursor to a
// tab stop and shifts the rest of the row's run, the scroll bar and the frame
// border included, while the emitter's shadow counts the cells it printed.
std::string code_text(std::string_view source) {
  auto text = std::string { };
  text.reserve(source.size());
  for (auto c : source) {
    if (c == '\t') {
      text += "    ";
    } else if (static_cast<unsigned char>(c) < 0x20 or c == 0x7F) {
      text += '?';
    } else {
      text += c;
    }
  }
  return text;
}

// A table block's plain text: non-empty cells of a row joined by one space and
// rows (header first) by a newline.
std::string table_text(markdown::Table const &table) {
  auto text = std::string { };
  auto append_row = [&](std::vector<std::vector<markdown::Span>> const &row) {
    auto row_text = std::string { };
    for (auto const &cell : row) {
      auto cell_text = flattened(cell);
      if (cell_text.empty()) {
        continue;
      }
      if (not row_text.empty()) {
        row_text += ' ';
      }
      row_text += cell_text;
    }
    if (row_text.empty()) {
      return;
    }
    if (not text.empty()) {
      text += '\n';
    }
    text += row_text;
  };
  append_row(table.header);
  for (auto const &row : table.rows) {
    append_row(row);
  }
  return text;
}

// The plain text of one block for context_text; a container block's child is
// the record source under the context point, so contents are not flattened
// across children here.
std::string block_text(markdown::Block const &block) {
  switch (block.kind) {
    case markdown::Block::Kind::PARAGRAPH:
    case markdown::Block::Kind::HEADING:
    case markdown::Block::Kind::ITEM:
    case markdown::Block::Kind::DETAILS:
      return span_text(block.spans);
    case markdown::Block::Kind::CODE: {
      auto text = std::string { };
      for (auto const &line : block.code_lines) {
        if (not text.empty()) {
          text += '\n';
        }
        text += code_text(line);
      }
      return text;
    }
    case markdown::Block::Kind::TABLE:
      return table_text(block.table);
    case markdown::Block::Kind::QUOTE:
      return block.callout;
    case markdown::Block::Kind::DIV:
    case markdown::Block::Kind::LIST:
    case markdown::Block::Kind::RULE:
    case markdown::Block::Kind::IMAGE:
      return { };
  }
  return { };
}

// The GitHub-style slug a heading's visible text maps to: ASCII letters are
// lowercased, whitespace becomes hyphens and other ASCII punctuation is
// dropped. Non-ASCII bytes pass through so UTF-8 headings keep their letters.
std::string heading_anchor(std::vector<markdown::Span> const &spans) {
  auto anchor = std::string { };
  for (auto c : flattened(spans)) {
    auto byte = static_cast<unsigned char>(c);
    if (byte >= 0x80) {
      anchor += c;
    } else if (std::isalnum(byte)) {
      anchor += static_cast<char>(std::tolower(byte));
    } else if (c == '-' or c == '_') {
      anchor += c;
    } else if (std::isspace(byte)) {
      anchor += '-';
    }
  }
  return anchor;
}

bool is_javascript(std::string const &uri) {
  constexpr auto prefix = std::string_view { "javascript:" };
  if (uri.size() < prefix.size()) {
    return false;
  }
  for (auto i = size_t { 0 }; i < prefix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(uri[i])) != prefix[i]) {
      return false;
    }
  }
  return true;
}

// Identifies one parsed fence source: StreamParser reuses a tail block's
// address when later lines extend it, so the plugin content cache compares
// this fingerprint beside the block pointer.
std::size_t block_fingerprint(markdown::Block const &block) {
  auto hash = std::hash<std::string_view> { }(block.info);
  for (auto const &line : block.code_lines) {
    hash ^= std::hash<std::string_view> { }(line) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
  }
  return hash;
}

// One table cell: the styled spans the renderer paints, their flattened text
// and the column's alignment.
struct MarkdownCell {
  std::vector<markdown::Span> spans;
  std::string text;
  markdown::Alignment alignment = markdown::Alignment::LEFT;
};

}

// The measure pass: places every content block at one width and records its
// absolute rectangle for the window renderer.
//
//   - A paragraph, heading and list item are wrapped by `wrap`; a heading
//     starts after its `#`-count marker.
//   - A quote records a gutter bar and lays its children out to its right; a
//     list hangs its items' continuation lines under the marker.
//   - A code block keeps its lines verbatim; a rule is one painted row.
//   - A table is measured through a detached Table and advances past its
//     preferred size.
struct MarkdownViewLayout {
  struct StyleContext {
    std::string const *style_class = nullptr;
    bool quote = false;
    markdown::Alignment alignment = markdown::Alignment::LEFT;
    std::string const *callout = nullptr;
  };

  MarkdownView &view;
  TextMetrics const &metrics;
  int line_height;
  int char_width;
  int spacing;
  std::vector<MarkdownView::BlockLayout> &records;
  std::vector<MarkdownView::StyledRect> &quote_bars;
  std::vector<MarkdownView::StyledRect> &style_boxes;
  int y = 0;

  static std::vector<MarkdownView::VisualLine> wrap(std::vector<markdown::Span> const &spans, int max_width, TextMetrics const &metrics, bool enabled);

  int class_width(std::string const &name) const;
  Insets class_padding(std::string const &name) const;
  Insets class_border_insets(std::string const &name) const;
  markdown::Alignment class_alignment(std::string const &name) const;
  Insets quote_padding() const;
  int max_line_width(std::vector<markdown::Span> const &spans, TextMetrics const &metrics) const;
  int details_busy_width() const;
  int preferred_width(markdown::Block const &block) const;

  void blocks(std::vector<markdown::Block> const &blocks, int left, int width, bool spaced, StyleContext const &style);
  void block(markdown::Block const &block, int left, int width, StyleContext const &style);
  void text(markdown::Block const &block, int marker_left, int text_left, int width, int heading_level, std::string marker, TextMetrics const &metrics, StyleContext const &style);
  void title(markdown::Block const &block, int left, int width, StyleContext const &style);
  void list(markdown::Block const &block, int left, int width, StyleContext const &style);
  void quote(markdown::Block const &block, int left, int width, StyleContext const &style);
  void div(markdown::Block const &block, int left, int width, StyleContext const &style);
  void details(markdown::Block const &block, int left, int width, StyleContext const &style);
  void busy(markdown::Block const &block, int left, int width, StyleContext const &style);
  void code(markdown::Block const &block, int left, int width, StyleContext const &style);
  void plugin_block(markdown::Block const &block, std::shared_ptr<markdown::BlockContent const> const &content, int left, int width, StyleContext const &style);
  void table_block(markdown::Block const &block, int left, int width, StyleContext const &style);
  void image_block(markdown::Block const &block, int left, int width, StyleContext const &style);
};

namespace {

// A preferred width that fills the available column. Kept below INT_MAX so a
// caller can add decoration or a marker without overflowing.
constexpr int fill_width = std::numeric_limits<int>::max() / 2;

int alignment_offset(markdown::Alignment alignment, int width, int content_width) {
  if (alignment == markdown::Alignment::RIGHT) {
    return std::max(0, width - content_width);
  }
  if (alignment == markdown::Alignment::CENTER) {
    return std::max(0, (width - content_width) / 2);
  }
  return 0;
}

markdown::Alignment parse_alignment(std::string const &value) {
  if (value == "RIGHT") {
    return markdown::Alignment::RIGHT;
  }
  if (value == "CENTER") {
    return markdown::Alignment::CENTER;
  }
  return markdown::Alignment::LEFT;
}

} // namespace

int MarkdownViewLayout::class_width(std::string const &name) const {
  if (name.empty()) {
    return 0;
  }
  auto columns = std::max(0, laf::LookAndFeel::get<int>(&this->view, MarkdownView::style_key(name, "Width"), 0));
  return columns * this->char_width;
}

Insets MarkdownViewLayout::class_padding(std::string const &name) const {
  if (name.empty()) {
    return { };
  }
  auto cells = laf::LookAndFeel::get<Insets>(&this->view, MarkdownView::style_key(name, "Padding"), Insets { });
  return Insets { cells.top * this->line_height, cells.left * this->char_width, cells.bottom * this->line_height, cells.right * this->char_width };
}

Insets MarkdownViewLayout::class_border_insets(std::string const &name) const {
  if (name.empty()) {
    return { };
  }
  // A class border surrounds a role block's bubble (not a quote's box, which
  // keeps its bar); its insets are already in the backend's units.
  auto border = laf::LookAndFeel::get_border(&this->view, MarkdownView::style_key(name, "Border"));
  return border ? border->get_border_insets(this->view) : Insets { };
}

markdown::Alignment MarkdownViewLayout::class_alignment(std::string const &name) const {
  if (name.empty()) {
    return markdown::Alignment::LEFT;
  }
  return parse_alignment(laf::LookAndFeel::get<std::string>(&this->view, MarkdownView::style_key(name, "Alignment"), "LEFT"));
}

Insets MarkdownViewLayout::quote_padding() const {
  auto cells = laf::LookAndFeel::get<Insets>(&this->view, "MarkdownView.QuotePadding", Insets { });
  return Insets { cells.top * this->line_height, cells.left * this->char_width, cells.bottom * this->line_height, cells.right * this->char_width };
}

int MarkdownViewLayout::max_line_width(std::vector<markdown::Span> const &spans, TextMetrics const &metrics) const {
  auto width = 0;
  for (auto const &line : wrap(spans, 0, metrics, false)) {
    width = std::max(width, line.width);
  }
  return width;
}

int MarkdownViewLayout::preferred_width(markdown::Block const &block) const {
  switch (block.kind) {
    case markdown::Block::Kind::PARAGRAPH:
      return max_line_width(block.spans, this->metrics);
    case markdown::Block::Kind::HEADING: {
      auto level = std::clamp(block.level, 1, 6);
      auto heading = screen.get_text_metrics(this->view.get_heading_style(level).font);
      return max_line_width(block.spans, heading ? *heading : this->metrics);
    }
    case markdown::Block::Kind::CODE: {
      if (this->view.find_block_plugin(block)) {
        // A plugin block wants the whole column, like a table or an image.
        return fill_width;
      }
      auto width = 0;
      for (auto const &line : block.code_lines) {
        width = std::max(width, this->metrics.get_width(code_text(line)));
      }
      return width;
    }
    case markdown::Block::Kind::ITEM: {
      auto width = max_line_width(block.spans, this->metrics);
      for (auto const &child : block.children) {
        width = std::max(width, preferred_width(child));
      }
      return width;
    }
    case markdown::Block::Kind::QUOTE: {
      auto width = 0;
      for (auto const &child : block.children) {
        width = std::max(width, preferred_width(child));
      }
      if (not block.callout.empty()) {
        width = std::max(width, this->metrics.get_width(block.callout));
      }
      auto border = laf::LookAndFeel::get_border(&this->view, "MarkdownView.QuoteBar");
      auto bar = border ? std::max(0, border->get_border_insets(this->view).left) : 0;
      auto padding = quote_padding();
      return std::min(fill_width, width + bar + this->char_width + padding.width());
    }
    case markdown::Block::Kind::DIV: {
      auto width = 0;
      for (auto const &child : block.children) {
        width = std::max(width, preferred_width(child));
      }
      width = std::min(fill_width, width + class_padding(block.style_class).width() + class_border_insets(block.style_class).width());
      auto cap = class_width(block.style_class);
      return cap > 0 ? std::min(width, cap) : width;
    }
    case markdown::Block::Kind::DETAILS: {
      auto width = this->metrics.get_width(disclosure_marker(false)) + max_line_width(block.spans, this->metrics);
      if (not this->view.is_collapsed(block)) {
        if (this->view.is_details_loading(block)) {
          width = std::max(width, this->details_busy_width());
        } else {
          for (auto const &child : block.children) {
            width = std::max(width, preferred_width(child));
          }
        }
      }
      width = std::min(fill_width, width + class_padding(block.style_class).width() + class_border_insets(block.style_class).width());
      auto cap = class_width(block.style_class);
      return cap > 0 ? std::min(width, cap) : width;
    }
    case markdown::Block::Kind::LIST: {
      auto width = 0;
      auto index = 0;
      for (auto const &item : block.children) {
        if (item.kind != markdown::Block::Kind::ITEM) {
          width = std::max(width, preferred_width(item));
          continue;
        }
        auto marker = std::string { };
        if (block.ordered) {
          marker = std::to_string(block.start + index) + ". ";
        }
        if (item.task) {
          marker += glyph(item.checked ? Symbols::CHECK_BOX_CHECKED : Symbols::CHECK_BOX) + " ";
        } else if (not block.ordered) {
          marker = glyph(Symbols::BULLET) + " ";
        }
        auto item_width = max_line_width(item.spans, this->metrics);
        for (auto const &child : item.children) {
          item_width = std::max(item_width, preferred_width(child));
        }
        width = std::max(width, std::min(fill_width, this->metrics.get_width(marker) + item_width));
        ++index;
      }
      return width;
    }
    case markdown::Block::Kind::RULE:
    case markdown::Block::Kind::TABLE:
    case markdown::Block::Kind::IMAGE:
      // A rule, table or image wants the whole column; the bubble caps it.
      return fill_width;
  }
  return 0;
}

void MarkdownViewLayout::blocks(std::vector<markdown::Block> const &blocks, int left, int width, bool spaced, StyleContext const &style) {
  for (auto i = size_t { 0 }; i < blocks.size(); ++i) {
    if (spaced and i > 0) {
      this->y += this->spacing;
    }
    block(blocks[i], left, width, style);
  }
}

void MarkdownViewLayout::block(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto inner = style;
  if (not block.style_class.empty()) {
    inner.style_class = &block.style_class;
    inner.alignment = class_alignment(block.style_class);
  }
  switch (block.kind) {
    case markdown::Block::Kind::PARAGRAPH:
      text(block, left, left, width, 0, { }, this->metrics, inner);
      return;
    case markdown::Block::Kind::HEADING: {
      auto level = std::clamp(block.level, 1, 6);
      auto prefix = std::string { "MarkdownView.Heading" } + std::to_string(level) + '.';
      auto before = std::max(0, laf::LookAndFeel::get<int>(&this->view, prefix + "MarginBefore", 0));
      auto after = std::max(0, laf::LookAndFeel::get<int>(&this->view, prefix + "MarginAfter", 0));
      if (this->y > 0) {
        this->y += before * this->line_height;
      }
      // A heading is an element of the document: no `#` marker is laid out and
      // its style carries the level, so the text starts at the block's left
      // edge and the level's font measures it.
      auto heading = screen.get_text_metrics(this->view.get_heading_style(level).font);
      text(block, left, left, width, level, { }, heading ? *heading : this->metrics, inner);
      this->y += after * this->line_height;
      return;
    }
    case markdown::Block::Kind::CODE:
      if (auto content = this->view.find_block_plugin(block)) {
        plugin_block(block, content, left, width, inner);
      } else {
        code(block, left, width, inner);
      }
      return;
    case markdown::Block::Kind::QUOTE:
      quote(block, left, width, inner);
      return;
    case markdown::Block::Kind::LIST:
      list(block, left, width, inner);
      return;
    case markdown::Block::Kind::ITEM:
      text(block, left, left, width, 0, { }, this->metrics, inner);
      blocks(block.children, left, width, false, inner);
      return;
    case markdown::Block::Kind::RULE: {
      auto record = MarkdownView::BlockLayout {
          &block, MarkdownView::BlockLayout::Kind::RULE, this->y, this->line_height,
          left, left, std::max(1, width), 0, 0, { } };
      record.quote = inner.quote;
      if (inner.style_class) {
        record.style_class = *inner.style_class;
      }
      if (inner.callout) {
        record.callout = *inner.callout;
      }
      this->records.push_back(std::move(record));
      this->y += this->line_height;
      return;
    }
    case markdown::Block::Kind::TABLE:
      table_block(block, left, width, inner);
      return;
    case markdown::Block::Kind::IMAGE:
      image_block(block, left, width, inner);
      return;
    case markdown::Block::Kind::DIV:
      div(block, left, width, inner);
      return;
    case markdown::Block::Kind::DETAILS:
      details(block, left, width, inner);
      return;
  }
}

void MarkdownViewLayout::text(markdown::Block const &block, int marker_left, int text_left, int width, int heading_level, std::string marker, TextMetrics const &metrics, StyleContext const &style) {
  auto wrapped = wrap(block.spans, width, metrics, true);
  auto step = std::max(1, metrics.get_line_height());
  auto height = int(wrapped.size()) * step;
  auto record = MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::TEXT, this->y, height,
      marker_left, text_left, width, 0, heading_level, std::move(marker) };
  record.quote = style.quote;
  record.alignment = style.alignment;
  if (style.style_class) {
    record.style_class = *style.style_class;
  }
  if (style.callout) {
    record.callout = *style.callout;
  }
  this->records.push_back(std::move(record));
  this->y += height;
}

void MarkdownViewLayout::title(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto record = MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::TITLE, this->y, this->line_height,
      left, left, width, 0, 0, { } };
  record.quote = true;
  record.callout_title = true;
  record.style_class = style.style_class ? *style.style_class : std::string { };
  record.title = block.callout;
  record.callout = block.callout;
  this->records.push_back(std::move(record));
  this->y += this->line_height;
}

void MarkdownViewLayout::list(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto index = 0;
  for (auto const &item : block.children) {
    if (item.kind != markdown::Block::Kind::ITEM) {
      this->block(item, left, width, style);
      continue;
    }

    auto marker = std::string { };
    if (block.ordered) {
      marker = std::to_string(block.start + index) + ". ";
    }
    if (item.task) {
      marker += glyph(item.checked ? Symbols::CHECK_BOX_CHECKED : Symbols::CHECK_BOX) + " ";
    } else if (not block.ordered) {
      marker = glyph(Symbols::BULLET) + " ";
    }

    auto item_style = style;
    if (not item.style_class.empty()) {
      item_style.style_class = &item.style_class;
    }
    auto marker_width = this->metrics.get_width(marker);
    auto text_left = left + marker_width;
    auto text_width = std::max(1, width - marker_width);
    text(item, left, text_left, text_width, 0, std::move(marker), this->metrics, item_style);
    if (not item.children.empty()) {
      blocks(item.children, text_left, text_width, false, item_style);
    }
    ++index;
  }
}

void MarkdownViewLayout::quote(markdown::Block const &block, int left, int width, StyleContext const &style) {
  // The quote bar is a line: its stroke decides how much room it occupies, the
  // same mapping a Border uses. The content keeps one cell of air beside it,
  // and the bubble shrinks to the widest child (a rule, table or image asks
  // for the whole column).
  auto border = laf::LookAndFeel::get_border(&this->view, "MarkdownView.QuoteBar");
  auto bar = border ? std::max(0, border->get_border_insets(this->view).left) : 0;
  auto padding = quote_padding();
  auto class_name = style.style_class ? *style.style_class : std::string { };
  auto alignment = style.style_class ? class_alignment(*style.style_class) : style.alignment;
  auto preferred = 0;
  for (auto const &child : block.children) {
    preferred = std::max(preferred, preferred_width(child));
  }
  if (not block.callout.empty()) {
    preferred = std::max(preferred, this->metrics.get_width(block.callout));
  }
  auto decoration = bar + this->char_width + padding.width();
  auto bubble_width = preferred >= width ? width : std::min(width, preferred + decoration);
  auto cap = class_width(class_name);
  if (cap > 0) {
    bubble_width = std::min(bubble_width, cap);
  }
  bubble_width = std::max(1, bubble_width);
  auto bubble_left = left + alignment_offset(alignment, width, bubble_width);
  auto content_left = bubble_left + bar + this->char_width + padding.left;
  auto content_width = std::max(1, bubble_width - bar - this->char_width - padding.width());
  auto start = this->y;
  auto bar_index = this->quote_bars.size();
  this->quote_bars.push_back({ });
  auto box_index = this->style_boxes.size();
  this->style_boxes.push_back({ });
  this->y += padding.top;
  auto inner = StyleContext { style.style_class, true, alignment, style.callout };
  if (not block.callout.empty()) {
    inner.callout = &block.callout;
    title(block, content_left, content_width, inner);
    if (not block.children.empty()) {
      this->y += this->spacing;
    }
  }
  blocks(block.children, content_left, content_width, true, inner);
  this->y += padding.bottom;
  this->quote_bars[bar_index] = MarkdownView::StyledRect { { bubble_left, start, bar, std::max(0, this->y - start) }, class_name, block.callout, true };
  this->style_boxes[box_index] = MarkdownView::StyledRect { { bubble_left, start, bubble_width, std::max(0, this->y - start) }, std::move(class_name), block.callout, true };
}

void MarkdownViewLayout::div(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto class_name = style.style_class ? *style.style_class : std::string { };
  auto padding = class_padding(class_name);
  auto border = class_border_insets(class_name);
  auto alignment = class_name.empty() ? style.alignment : class_alignment(class_name);
  auto preferred = 0;
  for (auto const &child : block.children) {
    preferred = std::max(preferred, preferred_width(child));
  }
  auto decoration = padding.width() + border.width();
  auto bubble_width = preferred >= width ? width : std::min(width, preferred + decoration);
  auto cap = class_width(class_name);
  if (cap > 0) {
    bubble_width = std::min(bubble_width, cap);
  }
  bubble_width = std::max(1, bubble_width);
  auto bubble_left = left + alignment_offset(alignment, width, bubble_width);
  auto content_left = bubble_left + border.left + padding.left;
  auto content_width = std::max(1, bubble_width - border.width() - padding.width());
  auto start = this->y;
  auto box_index = this->style_boxes.size();
  this->style_boxes.push_back({ });
  this->y += border.top + padding.top;
  auto inner = StyleContext { style.style_class, style.quote, alignment, style.callout };
  blocks(block.children, content_left, content_width, true, inner);
  this->y += padding.bottom + border.bottom;
  this->style_boxes[box_index] = MarkdownView::StyledRect { { bubble_left, start, bubble_width, std::max(0, this->y - start) }, class_name, { }, false };
}

int MarkdownViewLayout::details_busy_width() const {
  auto width = 0;
  auto const &frames = this->view.details_loading_frames;
  for (auto const &frame : frames) {
    width = std::max(width, this->metrics.get_width(frame));
  }
  if (not frames.empty()) {
    width += this->metrics.get_char_width(' ');
  }
  return width + this->metrics.get_width(this->view.details_loading_label);
}

void MarkdownViewLayout::busy(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto const busy_width = this->details_busy_width();
  auto const placed_width = std::min(std::max(1, width), std::max(0, busy_width));
  auto record = MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::BUSY, this->y, this->line_height,
      left, left, std::max(1, width), placed_width, 0, { } };
  record.quote = style.quote;
  record.alignment = style.alignment;
  if (style.style_class) {
    record.style_class = *style.style_class;
  }
  if (style.callout) {
    record.callout = *style.callout;
  }
  this->records.push_back(std::move(record));
  this->y += this->line_height;
}

void MarkdownViewLayout::details(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto const collapsed = this->view.is_collapsed(block);
  auto const loading = not collapsed and this->view.is_details_loading(block);
  auto const marker = disclosure_marker(collapsed);
  auto const marker_width = std::max(1, this->metrics.get_width(marker));
  auto const &class_name = block.style_class;
  if (class_name.empty()) {
    auto const inner = StyleContext { style.style_class, style.quote, style.alignment, style.callout };
    text(block, left, left + marker_width, std::max(1, width - marker_width), 0, marker, this->metrics, inner);
    if (not collapsed) {
      if (loading or not block.children.empty()) {
        this->y += this->spacing;
      }
      if (loading) {
        busy(block, left, width, inner);
      } else {
        blocks(block.children, left, width, true, inner);
      }
    }
    return;
  }
  auto const padding = class_padding(class_name);
  auto const border = class_border_insets(class_name);
  auto const alignment = class_alignment(class_name);
  auto preferred = marker_width + max_line_width(block.spans, this->metrics);
  if (not collapsed) {
    if (loading) {
      preferred = std::max(preferred, this->details_busy_width());
    } else {
      for (auto const &child : block.children) {
        preferred = std::max(preferred, preferred_width(child));
      }
    }
  }
  auto const decoration = padding.width() + border.width();
  auto bubble_width = preferred >= width ? width : std::min(width, preferred + decoration);
  auto cap = class_width(class_name);
  if (cap > 0) {
    bubble_width = std::min(bubble_width, cap);
  }
  bubble_width = std::max(1, bubble_width);
  auto const bubble_left = left + alignment_offset(alignment, width, bubble_width);
  auto const content_left = bubble_left + border.left + padding.left;
  auto const content_width = std::max(1, bubble_width - border.width() - padding.width());
  auto const start = this->y;
  auto const box_index = this->style_boxes.size();
  this->style_boxes.push_back({ });
  this->y += border.top + padding.top;
  auto const inner = StyleContext { &block.style_class, style.quote, alignment, style.callout };
  text(block, content_left, content_left + marker_width, std::max(1, content_width - marker_width), 0, marker, this->metrics, inner);
  if (not collapsed) {
    if (loading or not block.children.empty()) {
      this->y += this->spacing;
    }
    if (loading) {
      busy(block, content_left, content_width, inner);
    } else {
      blocks(block.children, content_left, content_width, true, inner);
    }
  }
  this->y += padding.bottom + border.bottom;
  this->style_boxes[box_index] = MarkdownView::StyledRect { { bubble_left, start, bubble_width, std::max(0, this->y - start) }, class_name, { }, false };
}

void MarkdownViewLayout::code(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto count = std::max<size_t>(1, block.code_lines.size());
  auto height = int(count) * this->line_height;
  auto record = MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::CODE, this->y, height,
      left, left, std::max(1, width), 0, 0, { } };
  record.quote = style.quote;
  if (style.style_class) {
    record.style_class = *style.style_class;
  }
  if (style.callout) {
    record.callout = *style.callout;
  }
  this->records.push_back(std::move(record));
  this->y += height;
}

void MarkdownViewLayout::plugin_block(markdown::Block const &block, std::shared_ptr<markdown::BlockContent const> const &content, int left, int width, StyleContext const &style) {
  auto size = content->get_preferred_size(std::max(1, width));
  auto placed_width = std::clamp(size.width, 1, std::max(1, width));
  auto placed_height = std::max(1, size.height);
  auto record = MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::PLUGIN, this->y, placed_height,
      left, left, std::max(1, width), placed_width, 0, { } };
  record.quote = style.quote;
  if (style.style_class) {
    record.style_class = *style.style_class;
  }
  if (style.callout) {
    record.callout = *style.callout;
  }
  this->records.push_back(std::move(record));
  this->y += placed_height;
}

void MarkdownViewLayout::table_block(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto table = this->view.make_table(block);
  table->fit_to_width(std::max(1, width));
  auto preferred = table->get_preferred_size();
  auto placed_width = std::max(1, preferred.width);
  auto placed_height = std::max(1, preferred.height);
  auto record = MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::TABLE, this->y, placed_height,
      left, left, std::max(1, width), placed_width, 0, { } };
  record.quote = style.quote;
  if (style.style_class) {
    record.style_class = *style.style_class;
  }
  if (style.callout) {
    record.callout = *style.callout;
  }
  this->records.push_back(std::move(record));
  this->y += placed_height;
}

void MarkdownViewLayout::image_block(markdown::Block const &block, int left, int width, StyleContext const &style) {
  auto image = this->view.load_image(block.image_path);
  auto max_rows = std::max(0, laf::LookAndFeel::get<int>(&this->view, "MarkdownView.Image.MaxHeight", 20));
  auto max_height = max_rows * this->line_height;
  auto size = image
      ? this->metrics.get_image_size(*image, std::max(1, width), max_height)
      : Dimension { std::min(std::max(1, width), 40 * this->char_width), 3 * this->line_height };
  if (max_height > 0) {
    size.height = std::min(size.height, max_height);
  }
  size.width = std::clamp(size.width, 1, std::max(1, width));
  size.height = std::max(1, size.height);
  auto record = MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::IMAGE, this->y, size.height,
      left, left, std::max(1, width), size.width, 0, { } };
  record.quote = style.quote;
  if (style.style_class) {
    record.style_class = *style.style_class;
  }
  if (style.callout) {
    record.callout = *style.callout;
  }
  this->records.push_back(std::move(record));
  this->y += size.height;
}

std::vector<MarkdownView::VisualLine> MarkdownViewLayout::wrap(std::vector<markdown::Span> const &spans, int max_width, TextMetrics const &metrics, bool enabled) {
  struct Atom {
    std::string text;
    Attributes attributes;
    bool code;
    std::shared_ptr<Hyperlink const> link;
    int width;
    bool space;
    bool hard_break;
    std::string style_class;
  };

  auto atoms = std::vector<Atom> { };
  for (auto const &span : spans) {
    if (span.text == "\n") {
      atoms.push_back(Atom { { "\n" }, Attributes::NONE, false, { }, 0, false, true, { } });
      continue;
    }
    auto const *data = span.text.data();
    auto size = span.text.size();
    for (auto at = size_t { 0 }; at < size;) {
      auto code_point = char32_t { };
      auto length = size_t(util::utf8_char_length(data + at, size - at));
      auto decoded = util::mb_to_c32(data + at, length, &code_point);
      if (code_point == '\t') {
        for (auto k = 0; k < 4; ++k) {
          atoms.push_back(Atom { " ", span.attributes, span.code, span.link, metrics.get_char_width(' '), true, false, span.style_class });
        }
        at += length;
        continue;
      }
      auto text = std::string(data + at, length);
      auto space = decoded > 0 and code_point == ' ';
      auto width = metrics.get_width(text);
      if (decoded <= 0 or (code_point < 0x20 and not space) or code_point == 0x7F) {
        text = "?";
        width = metrics.get_char_width('?');
      }
      atoms.push_back(Atom { std::move(text), span.attributes, span.code, span.link, width, space, false, span.style_class });
      at += length;
    }
  }

  auto lines = std::vector<MarkdownView::VisualLine> { };
  auto current = MarkdownView::VisualLine { };
  auto line_width = 0;

  auto append = [&](Atom const &atom) {
    if (not current.spans.empty()) {
      auto &last = current.spans.back();
      if (last.attributes == atom.attributes and last.code == atom.code and last.link == atom.link and
          last.style_class == atom.style_class) {
        last.text += atom.text;
        last.width += atom.width;
        line_width += atom.width;
        return;
      }
    }
    current.spans.push_back(MarkdownView::VisualSpan { line_width, atom.width, atom.text, atom.attributes, atom.code, atom.link, atom.style_class });
    line_width += atom.width;
  };

  auto finish = [&] {
    current.width = line_width;
    lines.push_back(std::move(current));
    current = { };
    line_width = 0;
  };

  auto const wrap_width = enabled ? max_width : 0;
  auto i = size_t { 0 };
  while (i < atoms.size()) {
    if (atoms[i].hard_break) {
      ++i;
      finish();
      continue;
    }

    auto spaces_start = i;
    auto space_width = 0;
    while (i < atoms.size() and atoms[i].space) {
      space_width += atoms[i].width;
      ++i;
    }
    if (i == atoms.size()) {
      break; // trailing spaces are trimmed
    }
    if (atoms[i].hard_break) {
      continue; // the hard break ends the line and drops the spaces
    }

    auto word_start = i;
    auto word_width = 0;
    while (i < atoms.size() and not atoms[i].space and not atoms[i].hard_break) {
      word_width += atoms[i].width;
      ++i;
    }

    if (wrap_width > 0 and line_width > 0 and line_width + space_width + word_width > wrap_width) {
      finish();
      space_width = 0;
    }
    if (line_width > 0 or wrap_width <= 0) {
      for (auto k = spaces_start; k < word_start; ++k) {
        append(atoms[k]);
      }
    }
    for (auto k = word_start; k < i; ++k) {
      if (wrap_width > 0 and line_width > 0 and line_width + atoms[k].width > wrap_width and atoms[k].width > 0) {
        finish();
      }
      append(atoms[k]);
    }
  }
  // An empty paragraph still needs its row (and its list marker), so the
  // function always returns at least one line.
  if (not current.spans.empty() or lines.empty()) {
    finish();
  }
  return lines;
}

namespace {

class MarkdownTableModel final: public TableModel {
  std::vector<std::vector<CellValue>> rows;

public:
  MarkdownTableModel(markdown::Table const &table, size_t columns) {
    this->rows.reserve(table.rows.size());
    for (auto const &source : table.rows) {
      auto row = std::vector<CellValue>(columns);
      for (auto column = size_t { 0 }; column < columns; ++column) {
        auto cell = MarkdownCell { };
        cell.alignment = column < table.alignments.size() ? table.alignments[column] : markdown::Alignment::LEFT;
        if (column < source.size()) {
          cell.spans = source[column];
          cell.text = flattened(cell.spans);
        }
        row[column] = CellValue(std::move(cell));
      }
      this->rows.push_back(std::move(row));
    }
  }

  size_t get_row_count() const override {
    return this->rows.size();
  }

  CellValue const *get_value_at(size_t row, size_t column) const override {
    if (row >= this->rows.size() or column >= this->rows[row].size()) {
      return nullptr;
    }
    return &this->rows[row][column];
  }

  std::string_view get_text_at(size_t row, size_t column, CellValue const &, std::string &) const override {
    if (row >= this->rows.size() or column >= this->rows[row].size()) {
      return { };
    }
    auto const *cell = this->rows[row][column].get_if<MarkdownCell>();
    return cell ? std::string_view { cell->text } : std::string_view { };
  }
};

class MarkdownCellRenderer final: public TableCellRenderer {
public:
  // The link the pointer is over, owned by the table; its spans paint inverted
  // so the hover is visible without the terminal pointer (OSC 22).
  std::string const *hovered_link = nullptr;

  // Whether cells emit the spans' OSC 8 targets; the view owns the switch.
  bool const *osc8_links = nullptr;
  int get_preferred_width(TableCellMeasure const &measure) const override {
    auto const *cell = measure.value.get_if<MarkdownCell>();
    auto metrics = screen.get_text_metrics();
    if (not cell or not metrics) {
      return TableCellRenderer::get_preferred_width(measure);
    }
    auto width = 0;
    for (auto const &line : MarkdownViewLayout::wrap(cell->spans, 0, *metrics, false)) {
      width = std::max(width, line.width);
    }
    return width;
  }

  int get_preferred_height(TableCellMeasure const &measure) const override {
    auto const *cell = measure.value.get_if<MarkdownCell>();
    auto metrics = screen.get_text_metrics();
    if (not cell or not metrics) {
      return TableCellRenderer::get_preferred_height(measure);
    }
    auto step = std::max(1, metrics->get_line_height());
    auto lines = MarkdownViewLayout::wrap(cell->spans, std::max(1, measure.text_width), *metrics, true);
    return int(lines.size()) * step;
  }

  void paint_cell(Graphics &g, TableCellContext const &context) const override {
    auto const *cell = context.value.get_if<MarkdownCell>();
    auto metrics = screen.get_text_metrics();
    if (not cell or not metrics) {
      TableCellRenderer::paint_cell(g, context);
      return;
    }

    auto step = std::max(1, metrics->get_line_height());
    auto code_background = laf::LookAndFeel::get<Color>(&context.table, "MarkdownView.CodeBackgroundColor", Color { 64, 64, 64 });
    auto code_foreground = laf::LookAndFeel::get<Color>(&context.table, "MarkdownView.CodeForegroundColor", Color { WHITE_COLOR });
    auto link_foreground = laf::LookAndFeel::get<Color>(&context.table, "MarkdownView.LinkForegroundColor", Color { 0, 0, 255 });
    auto base_foreground = g.get_foreground_color();
    auto class_color = [&context](std::string const &name, std::string_view suffix) -> std::optional<Color> {
      if (name.empty()) {
        return std::nullopt;
      }
      return laf::LookAndFeel::get<std::optional<Color>>(&context.table, MarkdownView::style_key(name, suffix));
    };

    auto y = 0;
    for (auto const &line : MarkdownViewLayout::wrap(cell->spans, std::max(1, context.text_width), *metrics, true)) {
      auto offset = 0;
      if (cell->alignment == markdown::Alignment::CENTER) {
        offset = std::max(0, (context.text_width - line.width) / 2);
      } else if (cell->alignment == markdown::Alignment::RIGHT) {
        offset = std::max(0, context.text_width - line.width);
      }
      for (auto const &span : line.spans) {
        auto x = context.text_x + offset + span.x;
        std::optional<Color> span_background;
        if (span.code) {
          span_background = code_background;
          g.set_background_color(code_background);
          g.fill_rect(x, y, span.width, step);
        }
        if (auto background = class_color(span.style_class, "BackgroundColor")) {
          span_background = background;
          g.set_background_color(*background);
          g.fill_rect(x, y, span.width, step);
        }
        g.set_background_color(span_background);
        auto foreground = base_foreground;
        if (span.code) {
          foreground = code_foreground;
        }
        if (span.link) {
          foreground = link_foreground;
        }
        if (auto color = class_color(span.style_class, "ForegroundColor")) {
          foreground = *color;
        }
        g.set_foreground_color(foreground);
        auto attributes = span.attributes;
        if (span.link) {
          attributes |= Attribute::UNDERLINE;
        }
        if (span.link and this->hovered_link and span.link->get_uri() == *this->hovered_link) {
          attributes |= Attribute::INVERSE;
        }
        g.set_hyperlink(terminal_hyperlink(span.link, this->osc8_links and *this->osc8_links));
        g.draw_string(span.text, x, y, attributes);
        g.set_hyperlink(std::shared_ptr<Hyperlink const> { });
      }
      y += step;
    }
  }
};

class MarkdownTable final: public Table {
public:
  // Called with the target of an activated link in a cell; returns whether
  // the program handled it. The view filters javascript: targets.
  std::function<bool(std::string const &)> on_link;

  // Whether a plain click (without a drag) activates a cell link; mirrors the
  // owning MarkdownView's LinkActivation mode.
  bool activate_links_on_click = false;

  // The link the pointer is over, painted inverted by the cell renderer.
  std::string hovered_link;

  bool is_sortable() const override {
    return false;
  }

  bool is_column_reorder_enabled() const override {
    return false;
  }

  // The link under a table-local point, empty when the point is not on the
  // link text of a body cell. Mirrors MarkdownCellRenderer::paint_cell: the
  // same wrap, text origin and alignment offsets place the span rectangles.
  std::string_view link_at(int x, int y) const {
    auto cell = get_cell_at(x, y);
    auto metrics = screen.get_text_metrics();
    if (not cell or not metrics) {
      return { };
    }
    auto const &value = get_value_at(cell->row, cell->column);
    auto const *content = value.get_if<MarkdownCell>();
    if (not content) {
      return { };
    }

    auto bounds = get_cell_bounds(cell->row, cell->column);
    auto local_x = x - bounds.x;
    auto local_y = y - bounds.y;
    auto text_x = get_cell_text_x(cell->row, cell->column);
    auto text_width = std::max(1, get_cell_text_width(cell->row, cell->column));
    auto step = std::max(1, metrics->get_line_height());
    auto line_y = 0;
    for (auto const &line : MarkdownViewLayout::wrap(content->spans, text_width, *metrics, true)) {
      auto offset = 0;
      if (content->alignment == markdown::Alignment::CENTER) {
        offset = std::max(0, (text_width - line.width) / 2);
      } else if (content->alignment == markdown::Alignment::RIGHT) {
        offset = std::max(0, text_width - line.width);
      }
      if (local_y >= line_y and local_y < line_y + step) {
        for (auto const &span : line.spans) {
          auto span_x = text_x + offset + span.x;
          if (span.link and local_x >= span_x and local_x < span_x + span.width) {
            return span.link->get_uri();
          }
        }
        return { };
      }
      line_y += step;
    }
    return { };
  }

protected:
  std::shared_ptr<laf::ComponentUI> create_ui() override;
};

class MarkdownTableUI final: public laf::TableUI {
  bool link_press = false;

protected:
  void mouse_pressed(MousePressEvent &e) override {
    auto &table = static_cast<MarkdownTable &>(*this->table);
    this->link_press = false;
    if (e.id == MousePressEvent::MOUSE_PRESSED and e.button == MouseEvent::LEFT_BUTTON) {
      if (e.modifiers & InputEvent::CTRL_DOWN) {
        if (activate(table, e.x, e.y)) {
          e.consume();
          return;
        }
      } else if (table.activate_links_on_click) {
        this->link_press = not table.link_at(e.x, e.y).empty();
      }
    }
    TableUI::mouse_pressed(e);
  }

  void mouse_clicked(MouseClickEvent &e) override {
    auto &table = static_cast<MarkdownTable &>(*this->table);
    auto const clicked = this->link_press;
    this->link_press = false;
    if (clicked and table.activate_links_on_click and e.button == MouseEvent::LEFT_BUTTON) {
      if (activate(table, e.x, e.y)) {
        e.consume();
        return;
      }
    }
    // The Ctrl+press already ran the link; a plain click belongs to the
    // table's selection and edit gestures unless the click mode handled it.
    TableUI::mouse_clicked(e);
  }

private:
  static bool activate(MarkdownTable &table, int x, int y) {
    auto link = std::string { table.link_at(x, y) };
    if (link.empty()) {
      return false;
    }
    return table.on_link ? table.on_link(link) : false;
  }
};

std::shared_ptr<laf::ComponentUI> MarkdownTable::create_ui() {
  return std::make_shared<MarkdownTableUI>();
}

}

DetailsOpenEvent::DetailsOpenEvent(std::shared_ptr<MarkdownView> source, markdown::Block const *block) :
    source(std::move(source)), block(block) {
}

std::function<void(std::string_view)> DetailsOpenEvent::defer() {
  if (not this->source or not this->block) {
    return { };
  }
  return this->source->begin_details_load(*this->block);
}

MarkdownView::MarkdownView() {
  this->viewport_listener = [this](ChangeEvent &) {
    viewport_changed();
  };
}

std::string MarkdownView::style_key(std::string_view name, std::string_view suffix) {
  return "MarkdownView.Class." + std::string(name) + "." + std::string(suffix);
}

std::string MarkdownView::callout_key(std::string_view kind, std::string_view suffix) {
  return "MarkdownView.Callout." + std::string(kind) + "." + std::string(suffix);
}

MarkdownView::HeadingStyle MarkdownView::get_heading_style(int level) const {
  level = std::clamp(level, 1, 6);
  auto prefix = std::string { "MarkdownView.Heading" } + std::to_string(level) + '.';

  auto base = screen.get_text_metrics();
  auto style = HeadingStyle { };
  style.font = laf::LookAndFeel::get<Font>(this, prefix + "Font", base ? base->get_font() : Font { });
  style.foreground_color = laf::LookAndFeel::get<std::optional<Color>>(this, prefix + "ForegroundColor");
  if (not style.foreground_color) {
    style.foreground_color = laf::LookAndFeel::get<std::optional<Color>>(this, "MarkdownView.HeadingForegroundColor");
  }

  auto underline = laf::LookAndFeel::get<std::string>(this, prefix + "Underline", "NONE");
  if (underline == "SINGLE") {
    style.underline = HeadingUnderline::SINGLE;
  } else if (underline == "DOUBLE") {
    style.underline = HeadingUnderline::DOUBLE;
  }
  style.caps = laf::LookAndFeel::get<bool>(this, prefix + "Caps", false);
  return style;
}

markdown::Outline MarkdownView::build_outline() const {
  return markdown::build_outline(this->stream.get_blocks());
}

std::size_t MarkdownView::top_level_index(markdown::Block const &block) const {
  auto contains = [&](auto &&self, markdown::Block const &candidate) -> bool {
    if (&candidate == &block) {
      return true;
    }
    for (auto const &child : candidate.children) {
      if (self(self, child)) {
        return true;
      }
    }
    return false;
  };
  auto const &blocks = this->stream.get_blocks();
  for (auto index = std::size_t { 0 }; index < blocks.size(); ++index) {
    if (contains(contains, blocks[index])) {
      return index;
    }
  }
  return blocks.size();
}

std::optional<int> MarkdownView::block_y(markdown::Block const &block) const {
  // A container block (a quote, a list) has no record of its own; its first
  // measurable descendant marks where it starts.
  for (auto const &record : this->block_layouts) {
    if (record.source == &block) {
      return record.y;
    }
  }
  for (auto const &child : block.children) {
    if (auto y = block_y(child)) {
      return y;
    }
  }
  return std::nullopt;
}

void MarkdownView::scroll_to_block(markdown::Block const *block) {
  if (not block or this->maximized_block) {
    return;
  }
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  auto const index = top_level_index(*block);
  if (index >= this->stream.get_blocks().size()) {
    return;
  }
  this->preserved_bottom = 0;
  if (expand_ancestors(*block)) {
    this->truncate_measure(index);
  }
  this->measure_upto(std::numeric_limits<int>::max(), index);
  this->refresh_view_size();
  auto y = block_y(*block);
  if (not y) {
    return;
  }
  // A block can sit at the viewport top only when the document has a viewport
  // worth of measured content below it; otherwise the position clamps to the
  // bottom of the measured range.
  this->measure_more(*y + std::max(1, viewport->get_height()));
  this->refresh_view_size();
  viewport->set_view_position(viewport->get_view_position().x, *y);
}

bool MarkdownView::is_collapsed(markdown::Block const &block) const {
  if (auto found = this->collapsed_overrides.find(&block); found != this->collapsed_overrides.end()) {
    return found->second;
  }
  return block.kind == markdown::Block::Kind::DETAILS and not block.open;
}

void MarkdownView::preserve_view_position() {
  if (auto viewport = get_viewport()) {
    auto const position = std::max(0, viewport->get_view_position().y);
    this->preserved_bottom = position > 0 ? position + std::max(1, viewport->get_height()) : 0;
  }
}

void MarkdownView::set_collapsed(markdown::Block const &block, bool collapsed) {
  if (block.kind != markdown::Block::Kind::DETAILS or is_collapsed(block) == collapsed) {
    return;
  }
  auto const index = top_level_index(block);
  if (index >= this->stream.get_blocks().size()) {
    return;
  }
  this->collapsed_overrides[&block] = collapsed;
  this->preserve_view_position();
  if (index < this->block_ranges.size()) {
    this->truncate_measure(index);
  }
  if (not collapsed and not this->pending_loads.contains(&block) and this->get_event_listener_count<DetailsOpenEvent>() > 0) {
    fire_event<DetailsOpenEvent>(std::static_pointer_cast<MarkdownView>(shared_from_this()), &block);
  }
  revalidate();
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

std::function<void(std::string_view)> MarkdownView::begin_details_load(markdown::Block const &block) {
  if (block.kind != markdown::Block::Kind::DETAILS or this->pending_loads.contains(&block) or
      this->top_level_index(block) >= this->stream.get_blocks().size()) {
    return { };
  }
  auto const id = this->next_load_id++;
  this->pending_loads.emplace(&block, PendingLoad { id });
  this->window_valid = false;
  auto weak = std::weak_ptr<MarkdownView>(std::static_pointer_cast<MarkdownView>(shared_from_this()));
  return [weak, block_ptr = &block, id](std::string_view markdown) {
    if (auto view = weak.lock()) {
      view->finish_details_load(block_ptr, id, markdown);
    }
  };
}

void MarkdownView::finish_details_load(markdown::Block const *block, std::uint64_t id, std::string_view markdown) {
  if (not block) {
    return;
  }
  auto found = this->pending_loads.find(block);
  if (found == this->pending_loads.end() or found->second.id != id) {
    return;
  }
  auto const index = this->top_level_index(*block);
  if (index >= this->stream.get_blocks().size()) {
    this->pending_loads.erase(found);
    this->remove_busy_child(block);
    return;
  }
  this->pending_loads.erase(found);
  this->remove_busy_child(block);
  this->preserve_view_position();
  if (not this->stream.set_details_body(block, markdown)) {
    revalidate();
    repaint();
    return;
  }
  this->prune_collapsed_blocks();
  this->measured_stable = std::min(this->measured_stable, index);
  if (index < this->block_ranges.size()) {
    this->truncate_measure(index);
  }
  this->measured_revision = this->stream.get_revision();
  this->window_valid = false;
  revalidate();
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

bool MarkdownView::is_details_loading(markdown::Block const &block) const {
  return this->pending_loads.contains(&block);
}

void MarkdownView::refresh_details_loading() {
  if (this->pending_loads.empty()) {
    return;
  }
  this->preserve_view_position();
  auto first = this->block_ranges.size();
  for (auto const &entry : this->pending_loads) {
    first = std::min(first, this->top_level_index(*entry.first));
  }
  if (first < this->block_ranges.size()) {
    this->truncate_measure(first);
  }
  this->clear_window_busy();
  this->window_valid = false;
  revalidate();
  repaint();
}

void MarkdownView::set_details_loading_label(std::string_view label) {
  auto value = std::string(label);
  if (value == this->details_loading_label) {
    return;
  }
  this->details_loading_label = std::move(value);
  this->refresh_details_loading();
}

void MarkdownView::set_details_loading_frames(std::span<std::string_view const> frames) {
  auto value = std::vector<std::string> { };
  value.reserve(frames.size());
  for (auto frame : frames) {
    value.emplace_back(frame);
  }
  if (value == this->details_loading_frames) {
    return;
  }
  this->details_loading_frames = std::move(value);
  this->refresh_details_loading();
}

void MarkdownView::set_details_loading_foreground(std::optional<Color> foreground) {
  if (foreground == this->details_loading_foreground) {
    return;
  }
  this->details_loading_foreground = foreground;
  this->refresh_details_loading();
}

markdown::Block const *MarkdownView::toggle_at(int x, int y) const {
  for (auto const &hit : this->toggle_hits) {
    if (hit.bounds.contains(x, y)) {
      return hit.block;
    }
  }
  return nullptr;
}

markdown::Block const *MarkdownView::get_context_details() const {
  if (not this->context_point_set) {
    return nullptr;
  }
  auto block = get_block_at(this->context_point.y);
  if (not block) {
    return nullptr;
  }
  auto find = [&](auto &&self, markdown::Block const &candidate, markdown::Block const *details) -> markdown::Block const * {
    if (&candidate == *block) {
      return candidate.kind == markdown::Block::Kind::DETAILS ? &candidate : details;
    }
    auto nearest = candidate.kind == markdown::Block::Kind::DETAILS ? &candidate : details;
    for (auto const &child : candidate.children) {
      if (auto found = self(self, child, nearest)) {
        return found;
      }
    }
    return nullptr;
  };
  for (auto const &top : this->stream.get_blocks()) {
    if (auto found = find(find, top, nullptr)) {
      return found;
    }
  }
  return nullptr;
}

bool MarkdownView::expand_ancestors(markdown::Block const &target) {
  auto changed = false;
  auto walk = [&](auto &&self, markdown::Block const &block, std::vector<markdown::Block const *> &ancestors) -> bool {
    if (&block == &target) {
      for (auto *ancestor : ancestors) {
        if (is_collapsed(*ancestor)) {
          this->collapsed_overrides[ancestor] = false;
          changed = true;
        }
      }
      return true;
    }
    auto pushes = block.kind == markdown::Block::Kind::DETAILS;
    if (pushes) {
      ancestors.push_back(&block);
    }
    for (auto const &child : block.children) {
      if (self(self, child, ancestors)) {
        return true;
      }
    }
    if (pushes) {
      ancestors.pop_back();
    }
    return false;
  };
  for (auto const &block : this->stream.get_blocks()) {
    auto ancestors = std::vector<markdown::Block const *> { };
    if (walk(walk, block, ancestors)) {
      break;
    }
  }
  return changed;
}

void MarkdownView::prune_collapsed_blocks() {
  this->prune_collapsed_blocks(this->stream.get_blocks().size());
}

void MarkdownView::prune_collapsed_blocks(std::size_t keep_blocks) {
  auto reachable = std::unordered_set<markdown::Block const *> { };
  auto visit = [&](auto &&self, markdown::Block const &block) -> void {
    reachable.insert(&block);
    for (auto const &child : block.children) {
      self(self, child);
    }
  };
  auto const &blocks = this->stream.get_blocks();
  auto const count = std::min(keep_blocks, blocks.size());
  for (auto index = std::size_t { 0 }; index < count; ++index) {
    visit(visit, blocks[index]);
  }
  for (auto it = this->collapsed_overrides.begin(); it != this->collapsed_overrides.end();) {
    if (reachable.contains(it->first)) {
      ++it;
    } else {
      it = this->collapsed_overrides.erase(it);
    }
  }
  for (auto it = this->pending_loads.begin(); it != this->pending_loads.end();) {
    if (reachable.contains(it->first)) {
      ++it;
    } else {
      this->remove_busy_child(it->first);
      it = this->pending_loads.erase(it);
    }
  }
}

bool MarkdownView::can_select_block() const {
  if (not this->context_point_set or this->block_ranges.empty()) {
    return false;
  }
  auto block = this->get_block_at(this->context_point.y);
  return block and this->top_level_index(**block) < this->block_ranges.size();
}

void MarkdownView::select_block() {
  auto block = this->get_block_at(this->context_point.y);
  if (not block) {
    return;
  }
  auto index = this->top_level_index(**block);
  if (index >= this->block_ranges.size()) {
    return;
  }
  // A block range is [start, end): the last row is end - 1, and the x at the
  // document's edge takes the whole row.
  auto const &range = this->block_ranges[index];
  this->set_selection({ 0, range.start_y }, { std::numeric_limits<int>::max(), std::max(range.start_y, range.end_y - 1) });
}

void MarkdownView::copy_block() {
  if (not this->context_point_set) {
    return;
  }
  auto block = get_block_at(this->context_point.y);
  if (not block) {
    return;
  }
  auto const index = top_level_index(**block);
  if (index >= this->block_ranges.size()) {
    return;
  }
  auto const &range = this->block_ranges[index];
  auto const start = SelectionPoint { 0, range.start_y };
  auto const end = SelectionPoint { std::numeric_limits<int>::max(), std::max(range.start_y, range.end_y - 1) };
  Clipboard::set_text(text_in_range(start, end));
}

Point MarkdownView::get_popup_menu_location() const {
  auto point = this->context_point_set ? this->context_point : this->selection_caret;
  return { point.x, point.y };
}

std::optional<markdown::Block const *> MarkdownView::get_block_at(int y) const {
  if (this->block_ranges.empty() or this->block_layouts.empty()) {
    return std::nullopt;
  }
  y = std::clamp(y, 0, std::max(0, this->document_height - 1));
  // The first range that reaches past `y`; a line in a gap between blocks
  // belongs to the block about to be read.
  auto range = std::lower_bound(this->block_ranges.begin(), this->block_ranges.end(), y,
                                [](BlockRange const &candidate, int line) { return candidate.end_y <= line; });
  for (; range != this->block_ranges.end(); ++range) {
    for (auto index = range->record_begin; index < range->record_end; ++index) {
      auto const &record = this->block_layouts[index];
      if (record.y + record.height > y) {
        return record.source;
      }
    }
  }
  return this->block_layouts.back().source;
}

void MarkdownView::init() {
  base::init();
  set_focusable(true);
  add_listener(MousePressEvent::MOUSE_PRESSED, [this](MousePressEvent &e) {
    on_mouse_pressed(e);
  });
  add_listener(MousePressEvent::MOUSE_RELEASED, [this](MousePressEvent &) {
    on_mouse_release();
  });
  add_listener(MouseClickEvent::MOUSE_CLICKED, [this](MouseClickEvent &e) {
    on_mouse_clicked(e);
  });
  add_listener([this](MouseMoveEvent &e) {
    on_mouse_moved(e);
  });
  add_listener({ MouseOverEvent::MOUSE_ENTERED, MouseOverEvent::MOUSE_EXITED }, [this](MouseOverEvent &e) {
    on_mouse_exited(e);
  });

  // The selection's context menu; a program replaces it by calling
  // set_component_popup_menu with its own menu.
  set_component_popup_menu(create_markdown_popup_menu(std::static_pointer_cast<MarkdownView>(shared_from_this())));
}

void MarkdownView::update_ui() {
  base::update_ui();
  auto sync = [this](auto const &children) {
    for (auto const &entry : children) {
      entry.second->set_background_color(get_background_color());
    }
  };
  sync(this->window_tables);
  sync(this->window_plugins);
  this->layout_valid = false;
  this->layout_width = -1;
  this->window_valid = false;
  revalidate();
  repaint();
}

std::shared_ptr<laf::ComponentUI> MarkdownView::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void MarkdownView::set_markdown(std::string markdown) {
  this->auto_scroll = false;
  this->auto_scroll_active = false;
  set_hovered_link({ });
  clear_window_tables();
  clear_window_plugins();
  clear_window_busy();
  this->plugin_content.clear();
  this->pending_loads.clear();
  this->selection_anchor = { };
  this->selection_caret = { };
  this->selection_dragged = false;
  this->link_press = false;
  // The records point into the stream's blocks: drop them before the old
  // document dies.
  this->block_layouts.clear();
  this->block_ranges.clear();
  this->quote_bar_layouts.clear();
  this->style_box_layouts.clear();
  this->lines.clear();
  this->quote_bars.clear();
  this->style_boxes.clear();
  this->link_hits.clear();
  this->toggle_hits.clear();
  this->collapsed_overrides.clear();
  this->images.clear();
  this->stream.reset(std::move(markdown));
  this->document_height = 1;
  this->preserved_bottom = 0;
  this->layout_valid = false;
  this->layout_width = -1;
  this->layout_metrics.reset();
  this->measured_stable = 0;
  this->measured_revision = this->stream.get_revision();
  this->window_valid = false;
  revalidate();
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

void MarkdownView::begin_markdown() {
  set_markdown({ });
  set_auto_scroll(true);
}

void MarkdownView::set_auto_scroll(bool auto_scroll) {
  this->auto_scroll = auto_scroll;
  // The request is explicit: setting it true pins now even when the policy
  // had stopped the follow on an earlier scroll.
  this->auto_scroll_active = auto_scroll;
  fire_event<ChangeEvent>(shared_from_this());
}

void MarkdownView::append_markdown(std::string_view bytes) {
  if (bytes.empty()) {
    return;
  }
  auto const measured_before = this->block_ranges.size();
  auto const blocks_before = this->stream.get_blocks().size();
  this->stream.append(bytes);
  if (this->stream.get_revision() == this->measured_revision) {
    return; // no complete line yet
  }
  stream_changed(this->auto_scroll_active or measured_before == blocks_before);
}

void MarkdownView::finish_markdown() {
  auto const measured_before = this->block_ranges.size();
  auto const blocks_before = this->stream.get_blocks().size();
  auto const revision = this->stream.get_revision();
  this->stream.finish();
  if (this->stream.get_revision() == revision) {
    return;
  }
  stream_changed(this->auto_scroll_active or measured_before == blocks_before);
}

std::size_t MarkdownView::get_block_count() const {
  return this->stream.get_blocks().size();
}

bool MarkdownView::replace_markdown_block(std::size_t index, std::string_view markdown) {
  if (index >= this->stream.get_blocks().size()) {
    return false;
  }
  set_hovered_link({ });
  clear_selection();
  this->selection_dragged = false;
  this->link_press = false;
  this->prune_collapsed_blocks(index);
  auto const was_measured = index < this->block_ranges.size();
  this->truncate_measure(index);
  if (not this->stream.replace_block(index, markdown)) {
    return false;
  }
  this->measured_stable = std::min(this->measured_stable, index);
  this->window_valid = false;
  revalidate();
  repaint();
  if (this->layout_valid and (this->auto_scroll_active or was_measured)) {
    this->measure_all();
    this->refresh_view_size();
    this->measured_revision = this->stream.get_revision();
  }
  fire_event<ChangeEvent>(shared_from_this());
  return true;
}

void MarkdownView::replace_markdown_tail(std::string_view markdown) {
  auto const blocks_before = this->stream.get_blocks().size();
  auto const keep = blocks_before == 0 ? std::size_t { 0 } : blocks_before - 1;
  set_hovered_link({ });
  clear_selection();
  this->selection_dragged = false;
  this->link_press = false;
  this->prune_collapsed_blocks(keep);
  auto const was_measured = keep < this->block_ranges.size() or blocks_before == 0;
  this->truncate_measure(keep);
  this->stream.replace_tail(markdown);
  this->measured_stable = std::min(this->measured_stable, keep);
  this->window_valid = false;
  revalidate();
  repaint();
  if (this->layout_valid and (this->auto_scroll_active or was_measured)) {
    this->measure_all();
    this->refresh_view_size();
    this->measured_revision = this->stream.get_revision();
  }
  fire_event<ChangeEvent>(shared_from_this());
}

void MarkdownView::add_block_plugin(std::shared_ptr<markdown::BlockPlugin> plugin) {
  if (not plugin or std::find(this->block_plugins.begin(), this->block_plugins.end(), plugin) != this->block_plugins.end()) {
    return;
  }
  this->block_plugins.push_back(std::move(plugin));
  reload_block_plugins();
}

void MarkdownView::remove_block_plugin(markdown::BlockPlugin const *plugin) {
  auto found = std::find_if(this->block_plugins.begin(), this->block_plugins.end(), [plugin](auto const &entry) {
    return entry.get() == plugin;
  });
  if (found == this->block_plugins.end()) {
    return;
  }
  this->block_plugins.erase(found);
  reload_block_plugins();
}

void MarkdownView::reload_block_plugins() {
  clear_window_plugins();
  this->plugin_content.clear();
  this->layout_valid = false;
  this->layout_width = -1;
  this->window_valid = false;
  revalidate();
  repaint();
}

std::shared_ptr<markdown::BlockContent const> MarkdownView::find_block_plugin(markdown::Block const &block) const {
  if (block.kind != markdown::Block::Kind::CODE or this->block_plugins.empty()) {
    return { };
  }
  auto fingerprint = block_fingerprint(block);
  if (auto found = this->plugin_content.find(&block); found != this->plugin_content.end() and found->second.fingerprint == fingerprint) {
    return found->second.content;
  }
  auto content = std::shared_ptr<markdown::BlockContent const> { };
  for (auto const &plugin : this->block_plugins) {
    if (plugin->handles(block)) {
      content = plugin->parse(block);
      break;
    }
  }
  this->plugin_content.insert_or_assign(&block, PluginContent { fingerprint, content });
  return content;
}

bool MarkdownView::is_block_maximized(markdown::Block const &block) const {
  return this->maximized_block == &block;
}

Component::MouseHit MarkdownView::find_mouse_event_target(Rectangle const &cell) const {
  if (this->maximized_block) {
    auto found = this->window_plugins.find(this->maximized_block);
    if (found != this->window_plugins.end() and found->second and found->second->is_visible()) {
      auto const &child = found->second;
      auto local = Rectangle { cell.x - child->get_x(), cell.y - child->get_y(), cell.width, cell.height };
      auto overlap = local & Rectangle { 0, 0, child->get_width(), child->get_height() };
      if (overlap.width > 0 and overlap.height > 0) {
        // The maximized child is painted over the document and its siblings,
        // so a record that still sits at these coordinates in the document
        // must not take the cell through a deeper descendant.
        if (auto target = child->get_mouse_event_target(local)) {
          auto depth = 0;
          for (auto c = target; c and c.get() != this; c = c->get_parent()) {
            ++depth;
          }
          return MouseHit { target, depth, true, overlap.width * overlap.height };
        }
        return { };
      }
    }
  }
  return Component::find_mouse_event_target(cell);
}

bool MarkdownView::set_block_maximized(markdown::Block const &block, bool maximized) {
  if (not maximized) {
    if (this->maximized_block != &block) {
      return false;
    }
    release_maximized_block();
    this->window_valid = false;
    revalidate();
    repaint(visible_rect());
    fire_event<ChangeEvent>(shared_from_this());
    return true;
  }
  if (this->maximized_block == &block) {
    return true;
  }
  auto child = this->window_plugins.find(&block);
  if (child == this->window_plugins.end() or not child->second or top_level_index(block) >= this->stream.get_blocks().size()) {
    return false;
  }
  if (this->maximized_block) {
    release_maximized_block();
  }
  this->maximized_block = &block;
  if (auto pane = find_scroll_pane()) {
    this->locked_scroll_pane = pane;
    pane->set_scroll_locked(true);
  }
  set_component_z_order(child->second, 0);
  this->window_valid = false;
  revalidate();
  repaint(visible_rect());
  fire_event<ChangeEvent>(shared_from_this());
  return true;
}

void MarkdownView::release_maximized_block() {
  this->maximized_block = nullptr;
  if (auto pane = this->locked_scroll_pane.lock()) {
    pane->set_scroll_locked(false);
  }
  this->locked_scroll_pane.reset();
}

Rectangle MarkdownView::visible_rect() const {
  if (auto viewport = get_viewport()) {
    auto const position = viewport->get_view_position();
    return { position.x, position.y, std::max(1, viewport->get_width()), std::max(1, viewport->get_height()) };
  }
  return { 0, 0, std::max(1, get_width()), std::max(1, get_height()) };
}

std::shared_ptr<ScrollPane> MarkdownView::find_scroll_pane() const {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
      return pane;
    }
  }
  return { };
}

void MarkdownView::set_base_path(std::string base_path) {
  this->base_path = std::move(base_path);
  this->layout_valid = false;
  this->layout_width = -1;
  this->window_valid = false;
  revalidate();
  repaint();
}

void MarkdownView::set_link_handler(std::function<bool(std::string_view)> handler) {
  this->link_handler = std::move(handler);
}

void MarkdownView::set_link_activation(LinkActivation activation) {
  this->link_activation = activation;
  this->link_press = false;
  for (auto &entry : this->window_tables) {
    if (auto table = std::dynamic_pointer_cast<MarkdownTable>(entry.second)) {
      table->activate_links_on_click = activation == LinkActivation::CLICK;
    }
  }
}

MarkdownView::LinkActivation MarkdownView::get_link_activation() const {
  return this->link_activation;
}

void MarkdownView::set_osc8_links(bool value) {
  if (this->osc8_links == value) {
    return;
  }
  this->osc8_links = value;
  repaint();
}

std::string MarkdownView::to_string() const {
  return describe("markdown view");
}

std::shared_ptr<Table> MarkdownView::make_table(markdown::Block const &block) {
  auto const &data = block.table;
  auto columns = std::max(data.header.size(), data.alignments.size());
  for (auto const &row : data.rows) {
    columns = std::max(columns, row.size());
  }

  auto column_model = std::make_shared<DefaultTableColumnModel>();
  for (auto column = size_t { 0 }; column < columns; ++column) {
    auto definition = TableColumn { };
    if (column < data.header.size()) {
      definition.title = flattened(data.header[column]);
    }
    definition.auto_width = true;
    definition.wrap = true;
    column_model->add_column(std::move(definition));
  }

  auto table = make_component<MarkdownTable>();
  // The table is an element of the document: its face is the document's
  // face, not the theme's generic table background (which can differ from
  // the view color and show through wrapped cells' blank space).
  table->set_background_color(get_background_color());
  table->set_model(std::make_shared<MarkdownTableModel>(data, columns));
  table->set_column_model(column_model);
  auto renderer = std::make_shared<MarkdownCellRenderer>();
  renderer->hovered_link = &table->hovered_link;
  renderer->osc8_links = &this->osc8_links;
  table->set_cell_renderer(std::move(renderer));
  table->on_link = [this](std::string const &uri) {
    return this->activate_target(uri);
  };
  table->activate_links_on_click = this->link_activation == LinkActivation::CLICK;
  // The table is the pointer's target inside its bounds, so it forwards the
  // press point to the view's context and the hover state to the view for the
  // pointer shape; inheriting the menu lets a right-click on a cell open the
  // view's context menu at that cell.
  auto *table_ptr = table.get();
  table->set_inherits_popup_menu(true);
  table->add_listener(MousePressEvent::MOUSE_PRESSED, [this, table_ptr](MousePressEvent &e) {
    this->context_point = { table_ptr->get_x() + e.x, table_ptr->get_y() + e.y };
    this->context_point_set = true;
  });
  table->add_listener([this, table_ptr](MouseMoveEvent &e) {
    auto link = table_ptr->link_at(e.x, e.y);
    if (link != table_ptr->hovered_link) {
      table_ptr->hovered_link = link;
      table_ptr->repaint();
    }
    set_hovered_link(table_ptr->hovered_link);
  });
  table->add_listener([this, table_ptr](MouseOverEvent &e) {
    if (e.type() == MouseOverEvent::MOUSE_EXITED) {
      if (not table_ptr->hovered_link.empty()) {
        table_ptr->hovered_link.clear();
        table_ptr->repaint();
      }
      set_hovered_link({ });
    }
  });
  table->get_selection_model()->add_listener([this, table = table.get()](TableSelectionEvent &e) {
    if (not e.new_cell) {
      return;
    }
    auto viewport = get_viewport();
    if (not viewport) {
      return;
    }
    auto bounds = table->get_cell_bounds(e.new_cell->row, e.new_cell->column);
    if (bounds.empty()) {
      return;
    }
    bounds.x += table->get_x();
    bounds.y += table->get_y();
    viewport->scroll_rect_to_visible(bounds);
  });
  return table;
}

std::string MarkdownView::resolve_image_path(std::string const &source) const {
  // A source with a URI scheme is not a local file; the view never reads the
  // network.
  if (source.empty() or source.find("://") != std::string::npos) {
    return { };
  }
  auto absolute = source.front() == '/' or source.front() == '\\' or (source.size() > 1 and source[1] == ':');
  if (this->base_path.empty() or absolute) {
    return source;
  }
  auto path = this->base_path;
  if (path.back() != '/' and path.back() != '\\') {
    path += '/';
  }
  return path + source;
}

std::shared_ptr<Image> MarkdownView::load_image(std::string const &source) {
  auto path = resolve_image_path(source);
  if (path.empty()) {
    return { };
  }
  auto found = this->image_cache.find(path);
  if (found != this->image_cache.end()) {
    return found->second;
  }
  auto image = Image::load(path);
  this->image_cache.emplace(std::move(path), image);
  return image;
}

void MarkdownView::register_drag_observer() {
  if (not this->drag_observer) {
    this->drag_observer = std::make_shared<MarkdownViewDragObserver>(std::static_pointer_cast<MarkdownView>(shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void MarkdownView::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void MarkdownView::on_mouse_release() {
  this->unregister_drag_observer();
}

void MarkdownView::on_mouse_drag(int x, int y) {
  if (not this->drag_observer) {
    return;
  }
  this->selection_dragged = true;
  this->link_press = false;
  // A drag past the viewport edge scrolls one line per event; the next event's
  // local y is already the new content position.
  if (auto viewport = get_viewport()) {
    auto position = viewport->get_view_position();
    auto page = std::max(1, viewport->get_height());
    if (y < position.y or y >= position.y + page) {
      auto target = y < position.y ? position.y - line_height() : position.y + line_height();
      this->ensure_measured_below(target, page);
      viewport->set_view_position(position.x, std::max(0, target));
    }
  }
  this->set_selection(this->selection_anchor, this->selection_point_at(x, y));
}

MarkdownView::SelectionPoint MarkdownView::selection_point_at(int x, int y) const {
  if (this->lines.empty()) {
    return { };
  }
  auto const *line = &this->lines.front();
  auto best = std::numeric_limits<int>::max();
  for (auto const &candidate : this->lines) {
    auto distance = 0;
    if (y < candidate.y) {
      distance = candidate.y - y;
    } else if (y >= candidate.y + candidate.step) {
      distance = y - (candidate.y + candidate.step - 1);
    }
    if (distance < best) {
      best = distance;
      line = &candidate;
    }
    if (distance == 0) {
      break;
    }
  }
  if (line->spans.empty()) {
    return { line->left, line->y };
  }
  auto text_left = line->spans.front().x;
  auto text_right = line->spans.back().x + line->spans.back().width;
  if (x <= text_left) {
    return { text_left, line->y };
  }
  if (x >= text_right) {
    return { text_right, line->y };
  }
  auto metrics = this->layout_metrics;
  if (not metrics) {
    metrics = screen.get_text_metrics();
  }
  if (not metrics) {
    return { text_left, line->y };
  }
  for (auto const &span : line->spans) {
    auto at = std::size_t(0);
    auto cell = span.x;
    while (at < span.text.size()) {
      auto length = util::utf8_char_length(span.text.data() + at, span.text.size() - at);
      auto glyph = std::string_view(span.text).substr(at, length);
      auto width = metrics->get_width(glyph);
      if (width > 0 and x < cell + width) {
        return { x - cell < cell + width - x ? cell : cell + width, line->y };
      }
      cell += width;
      at += length;
    }
  }
  return { text_right, line->y };
}

void MarkdownView::set_selection(SelectionPoint anchor, SelectionPoint caret) {
  if (anchor == this->selection_anchor and caret == this->selection_caret) {
    return;
  }
  this->selection_anchor = anchor;
  this->selection_caret = caret;
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

std::pair<MarkdownView::SelectionPoint, MarkdownView::SelectionPoint> MarkdownView::get_selection() const {
  auto const &first = this->selection_anchor;
  auto const &second = this->selection_caret;
  if (first.y > second.y or (first.y == second.y and first.x > second.x)) {
    return { second, first };
  }
  return { first, second };
}

void MarkdownView::clear_selection() {
  this->set_selection({ }, { });
}

void MarkdownView::select_all() {
  this->set_selection({ }, { std::numeric_limits<int>::max(), std::numeric_limits<int>::max() });
}

void MarkdownView::scroll_selection_to_visible() const {
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  auto const x = std::min(this->selection_caret.x, std::max(0, get_width() - 1));
  viewport->scroll_rect_to_visible(Rectangle { x, this->selection_caret.y, 1, line_height() });
}

std::string MarkdownView::selected_text() const {
  auto [start, end] = get_selection();
  return text_in_range(start, end);
}

std::string MarkdownView::context_text() const {
  if (this->has_selection()) {
    return this->selected_text();
  }
  auto const location = get_popup_menu_location();
  auto const block = get_block_at(location.y);
  return block ? block_text(**block) : std::string { };
}

std::string MarkdownView::text_in_range(SelectionPoint start, SelectionPoint end) const {
  auto metrics = this->layout_metrics;
  if (not metrics) {
    metrics = screen.get_text_metrics();
  }
  if (not metrics) {
    return { };
  }
  auto const document_end = std::max(1, this->document_height);
  auto const top = std::clamp(start.y, 0, document_end - 1);
  auto const bottom = end.y >= document_end ? document_end : std::max(top + 1, end.y + line_height());
  auto selected_lines = std::vector<VisualLine> { };
  for (auto const &range : this->block_ranges) {
    if (range.end_y <= top or range.start_y >= bottom) {
      continue;
    }
    for (auto index = range.record_begin; index < range.record_end; ++index) {
      auto const &record = this->block_layouts[index];
      if (record.y >= bottom or record.y + record.height <= top) {
        continue;
      }
      materialize_record(record, top, bottom, selected_lines, nullptr);
    }
  }
  auto text = std::string { };
  auto have_line = false;
  auto previous_bottom = 0;
  for (auto const &line : selected_lines) {
    if (line.y + line.step <= start.y) {
      continue;
    }
    if (line.y > end.y) {
      continue;
    }
    if (line.spans.empty()) {
      if (have_line) {
        text += '\n';
        if (line.y > previous_bottom) {
          text += '\n';
        }
      }
      previous_bottom = line.y + line.step;
      have_line = true;
      continue;
    }
    auto first = line.spans.front().x;
    auto last = line.spans.back().x + line.spans.back().width;
    auto x0 = line.y <= start.y ? std::clamp(start.x, first, last) : first;
    auto x1 = line.y >= end.y ? std::clamp(end.x, first, last) : last;
    if (x1 <= x0) {
      continue;
    }
    if (have_line) {
      text += '\n';
      if (line.y > previous_bottom) {
        text += '\n';
      }
    }
    for (auto const &span : line.spans) {
      auto at = std::size_t(0);
      auto cell = span.x;
      while (at < span.text.size()) {
        auto length = util::utf8_char_length(span.text.data() + at, span.text.size() - at);
        auto glyph = std::string_view(span.text).substr(at, length);
        auto width = metrics->get_width(glyph);
        if (width == 0 ? (cell >= x0 and cell <= x1) : (cell < x1 and cell + width > x0)) {
          text += glyph;
        }
        cell += width;
        at += length;
      }
    }
    previous_bottom = line.y + line.step;
    have_line = true;
  }
  return text;
}

void MarkdownView::copy() {
  if (not this->has_selection()) {
    return;
  }
  auto const end = get_selection().second;
  if (end.y >= std::numeric_limits<int>::max()) {
    this->measure_all();
  } else {
    this->measure_more(end.y + line_height());
  }
  this->refresh_view_size();
  Clipboard::set_text(this->selected_text());
}

bool MarkdownView::window_covers(int position, int page) const {
  if (not this->window_valid) {
    return false;
  }
  auto bottom = std::min(this->document_height, position + std::max(1, page));
  return position >= this->window_top and bottom <= this->window_bottom;
}

void MarkdownView::measure_more(int target_y) {
  measure_upto(target_y, std::numeric_limits<std::size_t>::max());
}

void MarkdownView::measure_upto(int target_y, std::size_t last_block) {
  if (not this->layout_valid or not this->layout_metrics) {
    return;
  }
  auto const &blocks = this->stream.get_blocks();
  auto const first_index = this->block_ranges.size();
  if (first_index >= blocks.size()) {
    this->measure_restore = false;
    return;
  }
  auto const available = std::max(1, this->layout_width);
  auto const step = std::max(1, this->layout_metrics->get_line_height());
  auto const cell = std::max(1, this->layout_metrics->get_char_width('M'));
  auto const spacing_rows = std::max(0, laf::LookAndFeel::get<int>(this, "MarkdownView.BlockSpacing", 1));
  auto const spacing = spacing_rows * step;
  auto const columns = std::max(0, laf::LookAndFeel::get<int>(this, "MarkdownView.ContentWidth", 0));
  auto const width = columns > 0 ? std::min(available, columns * cell) : available;
  auto const alignment = laf::LookAndFeel::get<std::string>(this, "MarkdownView.ContentAlignment", "LEFT");
  auto const left = alignment == "CENTER" ? (available - width) / 2 : alignment == "RIGHT" ? available - width : 0;
  auto layout = MarkdownViewLayout { *this, *this->layout_metrics, step, cell, spacing, this->block_layouts, this->quote_bar_layouts, this->style_box_layouts };
  auto y = this->block_ranges.empty() ? 0 : this->block_ranges.back().end_y;
  // A truncated frontier and the very first block must be measured; past them,
  // stop once the next block starts below the target. A jump also stops after
  // the block it needs.
  auto force = this->measure_restore or first_index == 0;
  this->measure_restore = false;
  for (auto index = first_index; index < blocks.size(); ++index) {
    if (index > last_block) {
      break;
    }
    auto const start = index == 0 ? 0 : y + spacing;
    if (not force and start >= target_y) {
      break;
    }
    force = false;
    layout.y = start;
    auto const first_record = this->block_layouts.size();
    auto const first_bar = this->quote_bar_layouts.size();
    auto const first_box = this->style_box_layouts.size();
    layout.block(blocks[index], left, width, { });
    y = layout.y;
    this->block_ranges.push_back(BlockRange {
        start, y, first_record, this->block_layouts.size(), first_bar, this->quote_bar_layouts.size(),
        first_box, this->style_box_layouts.size() });
  }
  this->document_height = std::max(1, y);
  this->measured_stable = std::min(this->stream.get_stable_block_count(), this->block_ranges.size());
  if (this->block_ranges.size() != first_index) {
    this->window_valid = false;
  }
}

void MarkdownView::measure_all() {
  measure_more(std::numeric_limits<int>::max());
}

void MarkdownView::ensure_measured_below(int top, int page) {
  this->measure_more(top + std::max(1, page) * 3);
  this->refresh_view_size();
}

void MarkdownView::stream_changed(bool measure_tail) {
  prune_collapsed_blocks();
  this->window_valid = false;
  revalidate();
  repaint();
  // A following view (and a frontier that was already at the end) measures the
  // appended blocks now so the content size, the scroll bar and the visible
  // end grow with the stream. A view the user scrolled away from lets the lazy
  // path measure on demand instead of scanning a large gap.
  if (measure_tail and this->layout_valid) {
    this->truncate_measure(this->measured_stable);
    this->measure_all();
    this->refresh_view_size();
    this->measured_revision = this->stream.get_revision();
  }
  fire_event<ChangeEvent>(shared_from_this());
}

void MarkdownView::pin_to_end() {
  if (not this->auto_scroll_active or this->following or this->maximized_block) {
    return;
  }
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  // A position sync can reach back into this method (the bar model listener
  // may move the viewport); one follow step is enough for the notification
  // that follows it to settle.
  this->following = true;
  auto const position = viewport->get_view_position();
  viewport->set_view_position(position.x, std::max(0, viewport->get_view_size().height));
  this->following = false;
}

void MarkdownView::truncate_measure(std::size_t first_block) {
  if (first_block >= this->block_ranges.size()) {
    return;
  }
  // A table or plugin child belongs to the records being dropped: the
  // re-parse may destroy or reuse its block object, so it cannot survive the
  // truncation, and a plugin block's parsed content is dropped with it.
  for (auto index = this->block_ranges[first_block].record_begin; index < this->block_layouts.size(); ++index) {
    auto const &record = this->block_layouts[index];
    if (record.kind == BlockLayout::Kind::PLUGIN) {
      if (record.source == this->maximized_block) {
        release_maximized_block();
      }
      this->plugin_content.erase(record.source);
      if (auto found = this->window_plugins.find(record.source); found != this->window_plugins.end()) {
        if (found->second->is_focus_owner()) {
          request_focus(FocusEvent::Cause::ACTIVATION);
        }
        remove(found->second);
        this->window_plugins.erase(found);
      }
      continue;
    }
    if (record.kind != BlockLayout::Kind::TABLE) {
      continue;
    }
    auto found = this->window_tables.find(record.source);
    if (found == this->window_tables.end()) {
      continue;
    }
    if (found->second->is_focus_owner()) {
      request_focus(FocusEvent::Cause::ACTIVATION);
    }
    remove(found->second);
    this->window_tables.erase(found);
  }
  this->block_layouts.resize(this->block_ranges[first_block].record_begin);
  this->quote_bar_layouts.resize(this->block_ranges[first_block].bar_begin);
  this->style_box_layouts.resize(this->block_ranges[first_block].box_begin);
  this->block_ranges.resize(first_block);
  this->document_height = first_block == 0 ? 1 : std::max(1, this->block_ranges.back().end_y);
  this->measured_stable = std::min(this->measured_stable, first_block);
  this->measure_restore = true;
  this->window_valid = false;
}

int MarkdownView::measure_target() const {
  auto viewport = get_viewport();
  if (not viewport) {
    // A nested or standalone view shows the whole document.
    return std::numeric_limits<int>::max();
  }
  auto const page = std::max(1, viewport->get_height());
  auto const position = std::max(0, viewport->get_view_position().y);
  auto const target = std::int64_t(position) + std::int64_t(page) * 3;
  return int(std::min<std::int64_t>(target, std::numeric_limits<int>::max()));
}

void MarkdownView::refresh_view_size() {
  auto const width = std::max(1, get_width());
  auto height = std::max(1, this->document_height);
  if (this->preserved_bottom > 0) {
    if (height >= this->preserved_bottom) {
      this->preserved_bottom = 0;
    } else {
      height = this->preserved_bottom;
    }
  }
  auto const preferred = Dimension { width, height };
  if (preferred == get_preferred_size()) {
    return;
  }
  set_preferred_size(preferred);
  if (auto viewport = get_viewport()) {
    viewport->set_view_size(width, height);
  }
  notify_window();
}

void MarkdownView::clear_window_tables() {
  clear_window_children(this->window_tables);
}

void MarkdownView::clear_window_plugins() {
  release_maximized_block();
  clear_window_children(this->window_plugins);
}

void MarkdownView::remove_busy_child(markdown::Block const *block) {
  if (auto found = this->window_busy.find(block); found != this->window_busy.end()) {
    found->second->set_running(false);
    remove(found->second);
    this->window_busy.erase(found);
  }
}

void MarkdownView::clear_window_busy() {
  for (auto &entry : this->window_busy) {
    entry.second->set_running(false);
    remove(entry.second);
  }
  this->window_busy.clear();
}

void MarkdownView::materialize_record(BlockLayout const &record, int top, int bottom, std::vector<VisualLine> &out, std::vector<LinkHit> *hits) const {
  auto const &metrics = *this->layout_metrics;
  auto step = std::max(1, metrics.get_line_height());
  switch (record.kind) {
    case BlockLayout::Kind::TEXT: {
      // A heading's own font may be larger than the document's; the measure
      // pass used the same metrics, so the line step and the wrapping match the
      // recorded height.
      auto heading_metrics = record.heading > 0 ? screen.get_text_metrics(get_heading_style(record.heading).font) : std::shared_ptr<TextMetrics> { };
      auto const &text_metrics = heading_metrics ? *heading_metrics : metrics;
      auto text_step = std::max(1, text_metrics.get_line_height());
      auto wrapped = MarkdownViewLayout::wrap(record.source->spans, record.width, text_metrics, true);
      auto marker_width = record.text_left - record.left;
      for (auto line_index = size_t { 0 }; line_index < wrapped.size(); ++line_index) {
        auto line_y = record.y + int(line_index) * text_step;
        if (line_y >= bottom or line_y + text_step <= top) {
          continue;
        }
        auto &wrapped_line = wrapped[line_index];
        auto offset = alignment_offset(record.alignment, record.width, wrapped_line.width);
        auto line = VisualLine { };
        line.y = line_y;
        line.left = line_index == 0 ? record.left + offset : record.text_left + offset;
        line.width = (line_index == 0 ? marker_width : 0) + wrapped_line.width;
        line.step = text_step;
        line.heading = record.heading;
        line.quote = record.quote;
        line.callout = record.callout;
        line.callout_title = record.callout_title;
        line.style_class = record.style_class;
        if (line_index == 0) {
          line.marker = record.marker;
        }
        for (auto &span : wrapped_line.spans) {
          span.x += record.text_left + offset;
          if (hits and span.link) {
            hits->push_back(LinkHit { { span.x, line_y, std::max(1, span.width), text_step }, span.link });
          }
        }
        line.spans = std::move(wrapped_line.spans);
        out.push_back(std::move(line));
      }
      return;
    }
    case BlockLayout::Kind::CODE:
    case BlockLayout::Kind::PLUGIN: {
      auto count = std::max<size_t>(1, record.source->code_lines.size());
      auto code_first = top > record.y ? size_t((top - record.y) / step) : 0;
      auto code_last = bottom > record.y ? size_t((bottom - record.y + step - 1) / step) : 0;
      code_last = std::min(code_last, count);
      // The fence's first word selects a lexer. The lines above the render
      // window still decide the state the visible ones start in, so the scan
      // runs from the block's first line and only the visible lines keep
      // their tokens. An unknown or empty info string leaves the code plain.
      // A PLUGIN record reaches this branch only from the copy path (the
      // window paints its child view): it writes the fence's source unhighlighted.
      auto highlighter = record.kind == BlockLayout::Kind::CODE
          ? syntax::find(record.source->info)
          : std::shared_ptr<syntax::Highlighter const> { };
      auto state = syntax::LineState { 0 };
      auto tokens = std::vector<syntax::Token> { };
      for (auto code_index = size_t { 0 }; code_index < code_last; ++code_index) {
        auto text = code_index < record.source->code_lines.size()
            ? code_text(record.source->code_lines[code_index])
            : std::string { };
        tokens.clear();
        if (highlighter and text.size() <= syntax::MAX_HIGHLIGHT_LINE) {
          state = highlighter->highlight(text, state, tokens);
        } else if (highlighter) {
          state = 0;
        }
        if (code_index < code_first) {
          continue;
        }
        auto line_y = record.y + int(code_index) * step;
        if (line_y >= bottom or line_y + step <= top) {
          continue;
        }
        auto line = VisualLine { };
        line.y = line_y;
        line.left = record.left;
        line.width = record.width;
        line.step = step;
        line.code = true;
        line.quote = record.quote;
        line.callout = record.callout;
        line.style_class = record.style_class;
        // One span per token run, with the unclassified bytes between tokens
        // kept as plain code spans so selection and copy cover the whole
        // line. The text is the display text (tabs expanded) the tokens were
        // scanned in.
        auto at = std::size_t { 0 };
        auto x = record.left;
        auto append = [&](std::size_t from, std::size_t to, syntax::TokenKind kind) {
          if (to <= from) {
            return;
          }
          auto piece = std::string_view(text).substr(from, to - from);
          auto width = metrics.get_width(piece);
          line.spans.push_back(VisualSpan { x, width, std::string(piece), Attributes::NONE, true, { }, { }, kind });
          x += width;
        };
        for (auto const &token : tokens) {
          auto start = std::min(text.size(), std::size_t(std::max(0, token.offset)));
          auto end = std::min(text.size(), start + std::size_t(std::max(0, token.length)));
          if (start > at) {
            append(at, start, syntax::TokenKind::NONE);
          }
          append(start, end, token.kind);
          at = std::max(at, end);
        }
        append(at, text.size(), syntax::TokenKind::NONE);
        out.push_back(std::move(line));
      }
      return;
    }
    case BlockLayout::Kind::RULE: {
      auto line = VisualLine { };
      line.y = record.y;
      line.left = record.left;
      line.width = record.width;
      line.step = step;
      line.rule = true;
      line.quote = record.quote;
      line.callout = record.callout;
      line.style_class = record.style_class;
      out.push_back(std::move(line));
      return;
    }
    case BlockLayout::Kind::TITLE: {
      auto line = VisualLine { };
      line.y = record.y;
      line.left = record.left;
      line.width = metrics.get_width(record.title);
      line.step = step;
      line.quote = true;
      line.callout_title = true;
      line.style_class = record.style_class;
      line.callout = record.source->callout;
      line.spans.push_back(VisualSpan { record.left, line.width, record.title, Attribute::BOLD, false, { }, record.style_class });
      out.push_back(std::move(line));
      return;
    }
    case BlockLayout::Kind::TABLE:
    case BlockLayout::Kind::IMAGE:
    case BlockLayout::Kind::BUSY:
      return;
  }
}

void MarkdownView::render_window() {
  auto viewport = get_viewport();
  auto top = 0;
  auto bottom = this->document_height;
  if (viewport) {
    auto page = std::max(1, viewport->get_height());
    auto position = std::max(0, viewport->get_view_position().y);
    auto margin = 2 * page;
    top = std::max(0, position - margin);
    bottom = std::min(this->document_height, position + page + margin);
    if (bottom <= top) {
      // Defensive: a stale position past the document still materializes the
      // last page instead of an empty window.
      top = std::clamp(top, 0, std::max(0, this->document_height - page));
      bottom = std::min(this->document_height, top + page);
    }
  }
  // A nested or standalone view has no scroll position of its own: it keeps
  // the whole document materialized. The window applies when the view is the
  // viewport's direct view.

  auto old_hovered = this->hovered_link;
  this->lines.clear();
  this->quote_bars.clear();
  this->style_boxes.clear();
  this->link_hits.clear();
  this->toggle_hits.clear();
  this->images.clear();

  auto needed_tables = std::unordered_set<markdown::Block const *> { };
  auto table_records = std::vector<BlockLayout const *> { };
  auto needed_plugins = std::unordered_set<markdown::Block const *> { };
  auto plugin_records = std::vector<BlockLayout const *> { };
  auto needed_busy = std::unordered_set<markdown::Block const *> { };
  auto busy_records = std::vector<BlockLayout const *> { };

  // The ranges are ordered by y, so the renderer jumps straight to the first
  // block that reaches the window and stops at the first one below it.
  auto first = std::lower_bound(this->block_ranges.begin(), this->block_ranges.end(), top,
                                [](BlockRange const &range, int y) { return range.end_y <= y; });
  for (auto range = first; range != this->block_ranges.end() and range->start_y < bottom; ++range) {
    for (auto index = range->record_begin; index < range->record_end; ++index) {
      auto const &record = this->block_layouts[index];
      if (record.y >= bottom or record.y + record.height <= top) {
        continue;
      }
      if (record.kind == BlockLayout::Kind::TEXT and record.source->kind == markdown::Block::Kind::DETAILS) {
        auto width = std::max(1, (record.text_left - record.left) + record.width);
        this->toggle_hits.push_back(ToggleHit { { record.left, record.y, width, std::max(1, record.height) }, record.source });
      }
      if (record.kind == BlockLayout::Kind::BUSY) {
        needed_busy.insert(record.source);
        busy_records.push_back(&record);
      } else if (record.kind == BlockLayout::Kind::TABLE) {
        needed_tables.insert(record.source);
        table_records.push_back(&record);
      } else if (record.kind == BlockLayout::Kind::PLUGIN) {
        needed_plugins.insert(record.source);
        plugin_records.push_back(&record);
      } else if (record.kind == BlockLayout::Kind::IMAGE) {
        this->images.push_back(ImagePlacement {
            load_image(record.source->image_path), { record.left, record.y, record.placed_width, record.height }, record.source->image_alt });
      } else {
        materialize_record(record, top, bottom, this->lines, &this->link_hits);
      }
    }
    for (auto bar_index = range->bar_begin; bar_index < range->bar_end; ++bar_index) {
      auto const &bar = this->quote_bar_layouts[bar_index];
      if (bar.bounds.y < bottom and bar.bounds.y + bar.bounds.height > top) {
        this->quote_bars.push_back(bar);
      }
    }
    for (auto box_index = range->box_begin; box_index < range->box_end; ++box_index) {
      auto const &box = this->style_box_layouts[box_index];
      if (box.bounds.y < bottom and box.bounds.y + box.bounds.height > top) {
        this->style_boxes.push_back(box);
      }
    }
  }

  for (auto const *record : table_records) {
    auto found = this->window_tables.find(record->source);
    if (found == this->window_tables.end()) {
      auto table = make_table(*record->source);
      table->fit_to_width(std::max(1, record->width));
      table->set_bounds(record->left, record->y, record->placed_width, record->height);
      add(table);
      this->window_tables.emplace(record->source, std::move(table));
    } else {
      auto &table = found->second;
      table->fit_to_width(std::max(1, record->width));
      table->set_bounds(record->left, record->y, record->placed_width, record->height);
    }
  }

  for (auto it = this->window_tables.begin(); it != this->window_tables.end();) {
    if (needed_tables.contains(it->first)) {
      ++it;
      continue;
    }
    if (it->second->is_focus_owner()) {
      request_focus(FocusEvent::Cause::ACTIVATION);
    }
    remove(it->second);
    it = this->window_tables.erase(it);
  }

  // A plugin child paints its block's content; the view owns the child and
  // hands it the document's face so an unstyled diagram blends in. A
  // maximized child fills the visible viewport instead of its record bounds.
  auto plugin_bounds = [this](BlockLayout const &record) {
    if (record.source == this->maximized_block) {
      return this->visible_rect();
    }
    return Rectangle { record.left, record.y, record.placed_width, record.height };
  };
  for (auto const *record : plugin_records) {
    auto found = this->window_plugins.find(record->source);
    if (found == this->window_plugins.end()) {
      auto content = find_block_plugin(*record->source);
      auto plugin_view = content ? content->create_view() : std::shared_ptr<Component> { };
      if (not plugin_view) {
        continue;
      }
      plugin_view->set_background_color(get_background_color());
      auto const bounds = plugin_bounds(*record);
      plugin_view->set_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
      add(plugin_view);
      this->window_plugins.emplace(record->source, std::move(plugin_view));
    } else {
      auto &plugin_view = found->second;
      plugin_view->set_background_color(get_background_color());
      auto const bounds = plugin_bounds(*record);
      plugin_view->set_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
    }
  }
  // A maximized block stays materialized at the viewport rect even when its
  // own record is outside the document window (a width reflow can move it).
  if (this->maximized_block) {
    needed_plugins.insert(this->maximized_block);
    if (auto found = this->window_plugins.find(this->maximized_block); found != this->window_plugins.end()) {
      auto const bounds = this->visible_rect();
      found->second->set_background_color(get_background_color());
      found->second->set_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
      if (get_component_z_order(found->second) != 0) {
        set_component_z_order(found->second, 0);
      }
    }
  }
  for (auto it = this->window_plugins.begin(); it != this->window_plugins.end();) {
    if (needed_plugins.contains(it->first)) {
      ++it;
      continue;
    }
    if (it->first == this->maximized_block) {
      release_maximized_block();
    }
    if (it->second->is_focus_owner()) {
      request_focus(FocusEvent::Cause::ACTIVATION);
    }
    remove(it->second);
    it = this->window_plugins.erase(it);
  }

  auto busy_foreground = [this](std::string const &style_class) -> std::optional<Color> {
    if (this->details_loading_foreground) {
      return this->details_loading_foreground;
    }
    auto color = style_class.empty()
        ? std::optional<Color> { }
        : laf::LookAndFeel::get<std::optional<Color>>(this, MarkdownView::style_key(style_class, "ForegroundColor"));
    if (not color) {
      color = laf::LookAndFeel::get<std::optional<Color>>(this, "MarkdownView.ForegroundColor");
    }
    return color;
  };
  auto frame_views = std::vector<std::string_view> { };
  frame_views.reserve(this->details_loading_frames.size());
  for (auto const &frame : this->details_loading_frames) {
    frame_views.emplace_back(frame);
  }
  for (auto const *record : busy_records) {
    auto found = this->window_busy.find(record->source);
    if (found == this->window_busy.end()) {
      auto indicator = make_component<BusyIndicator>(std::string_view { this->details_loading_label }, frame_views);
      indicator->set_running(true);
      add(indicator);
      found = this->window_busy.emplace(record->source, std::move(indicator)).first;
    }
    auto &indicator = found->second;
    indicator->set_foreground_color(busy_foreground(record->style_class));
    auto const x = record->left + alignment_offset(record->alignment, record->width, record->placed_width);
    indicator->set_bounds(x, record->y, record->placed_width, record->height);
  }
  for (auto it = this->window_busy.begin(); it != this->window_busy.end();) {
    if (needed_busy.contains(it->first)) {
      ++it;
      continue;
    }
    it->second->set_running(false);
    remove(it->second);
    it = this->window_busy.erase(it);
  }

  auto link_visible = [&](std::string_view uri) {
    if (std::any_of(this->link_hits.begin(), this->link_hits.end(), [&](LinkHit const &hit) {
          return hit.link and hit.link->get_uri() == uri;
        })) {
      return true;
    }
    return std::any_of(this->window_tables.begin(), this->window_tables.end(), [&](auto const &entry) {
      auto table = std::dynamic_pointer_cast<MarkdownTable>(entry.second);
      return table and std::string_view { table->hovered_link } == uri;
    });
  };
  if (not old_hovered.empty() and not link_visible(old_hovered)) {
    this->hovered_link.clear();
    terminal.set_pointer_shape({ });
  }

  this->window_top = top;
  this->window_bottom = bottom;
  this->window_valid = true;
}

void MarkdownView::do_layout() {
  base::do_layout();

  auto const width = std::max(1, get_width());
  auto metrics = std::shared_ptr<TextMetrics const>(screen.get_text_metrics());
  if (not metrics) {
    metrics = std::make_shared<TextMetrics>(Font { });
  }
  auto const metrics_changed = this->layout_metrics != metrics;
  if (not this->layout_valid or this->layout_width != width or metrics_changed) {
    // A new width or metric invalidates every recorded height; the visible
    // band is measured below and the rest on demand. Table children survive:
    // their blocks did not move, and the render refits them.
    this->block_layouts.clear();
    this->block_ranges.clear();
    this->quote_bar_layouts.clear();
    this->style_box_layouts.clear();
    this->document_height = 1;
    this->layout_width = width;
    this->layout_valid = true;
    this->layout_metrics = metrics;
    this->measured_stable = 0;
    this->measured_revision = this->stream.get_revision();
    this->window_valid = false;
  }

  // The open tail of a stream was re-parsed: every record derived from it is
  // stale. Blocks before the parser's stable prefix keep their layout.
  if (this->measured_revision != this->stream.get_revision()) {
    auto const first = std::min({ this->measured_stable, this->stream.get_stable_block_count(), this->block_ranges.size() });
    this->truncate_measure(first);
    this->measured_revision = this->stream.get_revision();
  }

  this->measure_more(this->auto_scroll_active ? std::numeric_limits<int>::max() : this->measure_target());
  if (this->maximized_block) {
    // A width reflow drops the records; keep the maximized block measured so
    // restoring it has its record back and the outline stays in step.
    auto const index = top_level_index(*this->maximized_block);
    if (index < this->stream.get_blocks().size() and index >= this->block_ranges.size()) {
      this->measure_upto(std::numeric_limits<int>::max(), index);
    }
  }
  this->refresh_view_size();
  fire_event<ChangeEvent>(shared_from_this());
  if (not this->window_valid) {
    this->render_window();
  }
}

std::string_view MarkdownView::find_link(int x, int y) const {
  for (auto const &hit : this->link_hits) {
    if (hit.bounds.contains(x, y)) {
      return hit.link ? hit.link->get_uri() : std::string_view { };
    }
  }
  return { };
}

std::string MarkdownView::context_link() const {
  if (not this->context_point_set) {
    return { };
  }
  auto const point = get_popup_menu_location();
  if (auto link = find_link(point.x, point.y); not link.empty()) {
    return std::string { link };
  }
  for (auto const &entry : this->window_tables) {
    auto const &table = entry.second;
    if (not table or not table->get_bounds().contains(point.x, point.y)) {
      continue;
    }
    if (auto markdown_table = std::dynamic_pointer_cast<MarkdownTable>(table)) {
      auto link = markdown_table->link_at(point.x - table->get_x(), point.y - table->get_y());
      if (not link.empty()) {
        return std::string { link };
      }
    }
  }
  return { };
}

bool MarkdownView::scroll_to_anchor(std::string_view anchor) {
  if (anchor.empty()) {
    return false;
  }
  auto used = std::unordered_set<std::string> { };
  auto match = [&](auto &&self, markdown::Block const &block) -> markdown::Block const * {
    if (block.kind == markdown::Block::Kind::HEADING) {
      auto base = heading_anchor(block.spans);
      auto slug = base;
      for (auto suffix = 1; used.contains(slug); ++suffix) {
        slug = base + '-' + std::to_string(suffix);
      }
      used.insert(slug);
      if (slug == anchor) {
        return &block;
      }
    }
    for (auto const &child : block.children) {
      if (auto found = self(self, child)) {
        return found;
      }
    }
    return nullptr;
  };
  auto heading = static_cast<markdown::Block const *>(nullptr);
  for (auto const &block : this->stream.get_blocks()) {
    if (auto found = match(match, block)) {
      heading = found;
      break;
    }
  }
  if (not heading) {
    return false;
  }
  set_auto_scroll(false);
  scroll_to_block(heading);
  return true;
}

bool MarkdownView::activate_target(std::string_view target) {
  // Navigation and the handler may replace the document, which drops the
  // hit's URI; the URI has to outlive the call on its own.
  auto uri = std::string(target);
  if (is_javascript(uri)) {
    return false;
  }
  if (is_fragment_uri(uri) and scroll_to_anchor(std::string_view(uri).substr(1))) {
    return true;
  }
  return this->link_handler ? this->link_handler(uri) : false;
}

bool MarkdownView::activate_link(int x, int y) {
  auto target = find_link(x, y);
  if (target.empty()) {
    return false;
  }
  return activate_target(target);
}

void MarkdownView::set_hovered_link(std::string_view link) {
  if (link == this->hovered_link) {
    return;
  }
  repaint_link(this->hovered_link);
  this->hovered_link = link;
  repaint_link(this->hovered_link);
  terminal.set_pointer_shape(this->hovered_link.empty() ? std::string_view { } : std::string_view { "pointer" });
}

void MarkdownView::repaint_link(std::string_view uri) {
  if (uri.empty()) {
    return;
  }
  for (auto const &hit : this->link_hits) {
    if (hit.link and hit.link->get_uri() == uri) {
      repaint(hit.bounds.x, hit.bounds.y, hit.bounds.width, hit.bounds.height);
    }
  }
}

void MarkdownView::on_mouse_pressed(MousePressEvent &e) {
  if (e.id != MousePressEvent::MOUSE_PRESSED) {
    return;
  }
  // The last press is where the keyboard popup trigger opens and where Select
  // Block and the context accessors look; the point is kept raw so link and
  // table hit-testing see the exact pointer cell. The popup trigger itself
  // leaves the selection alone (the menu opens after this handler runs).
  auto point = this->selection_point_at(e.x, e.y);
  this->context_point = { e.x, e.y };
  this->context_point_set = true;
  if (e.is_popup_trigger) {
    return;
  }
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
  this->selection_dragged = false;
  this->link_press = false;
  if (ctrl and activate_link(e.x, e.y)) {
    // The link owns the Ctrl+click; the caret and the selection stay where
    // they were.
    request_focus(FocusEvent::Cause::ACTIVATION);
    e.consume();
    return;
  }
  auto const on_link = not find_link(e.x, e.y).empty();
  if (not ctrl and not shift) {
    if (this->link_activation == LinkActivation::CLICK and on_link) {
      this->link_press = true;
    } else if (auto *block = toggle_at(e.x, e.y)) {
      request_focus(FocusEvent::Cause::ACTIVATION);
      set_collapsed(*block, not is_collapsed(*block));
      e.consume();
      return;
    }
  }
  if (shift) {
    this->set_selection(this->has_selection() ? this->selection_anchor : this->selection_caret, point);
  } else {
    this->set_selection(point, point);
  }
  this->register_drag_observer();
  request_focus(FocusEvent::Cause::ACTIVATION);
  e.consume();
}

void MarkdownView::on_mouse_clicked(MouseClickEvent &e) {
  request_focus(FocusEvent::Cause::ACTIVATION);
  auto const pressed_on_link = this->link_press;
  this->link_press = false;
  if (this->selection_dragged) {
    // The gesture was a selection drag; its release must not open a link the
    // pointer happened to cross.
    this->selection_dragged = false;
    e.consume();
    return;
  }
  if (this->link_activation == LinkActivation::CLICK and pressed_on_link and
      e.button == MouseEvent::LEFT_BUTTON and activate_link(e.x, e.y)) {
    e.consume();
    return;
  }
  // Ctrl+press already ran the link; a plain click is the selection gesture
  // unless CLICK mode consumed it above.
}

void MarkdownView::on_mouse_moved(MouseMoveEvent &e) {
  set_hovered_link(find_link(e.x, e.y));
}

void MarkdownView::on_mouse_exited(MouseOverEvent &e) {
  if (e.type() == MouseOverEvent::MOUSE_EXITED) {
    set_hovered_link({ });
  }
}

void MarkdownView::on_key_pressed(KeyEvent &e) {
  auto viewport = get_viewport();
  if (not viewport or this->maximized_block) {
    return;
  }
  auto position = viewport->get_view_position();
  auto visible = Rectangle { position.x, position.y, viewport->get_width(), viewport->get_height() };
  auto step = std::max(1, line_height());
  auto page = get_scrollable_block_increment(visible, Orientation::VERTICAL);
  auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto code = e.get_key_code();
  if (ctrl and code == KeyEvent::VK_A) {
    select_all();
    e.consume();
    return;
  }
  if (ctrl and (code == KeyEvent::VK_C or code == KeyEvent::VK_INSERT)) {
    copy();
    e.consume();
    return;
  }
  if (shift) {
    auto point = this->selection_caret;
    if (not this->has_selection()) {
      point = this->selection_point_at(visible.x, visible.y);
      this->selection_anchor = point;
    }
    auto handled = true;
    switch (code) {
      case KeyEvent::VK_UP:
        point.y -= step;
        break;
      case KeyEvent::VK_DOWN:
        point.y += step;
        break;
      case KeyEvent::VK_PAGE_UP:
        point.y -= page;
        break;
      case KeyEvent::VK_PAGE_DOWN:
        point.y += page;
        break;
      case KeyEvent::VK_HOME:
        point.x = 0;
        break;
      case KeyEvent::VK_END:
        point.x = std::numeric_limits<int>::max();
        break;
      case KeyEvent::VK_LEFT:
        point = this->selection_point_at(std::max(0, std::min(point.x, std::max(0, get_width() - 1)) - cell_width()), point.y);
        break;
      case KeyEvent::VK_RIGHT:
        point = this->selection_point_at(std::min(std::max(0, get_width() - 1), point.x + cell_width()), point.y);
        break;
      default:
        handled = false;
        break;
    }
    if (handled) {
      if (point.y > this->document_height) {
        this->ensure_measured_below(point.y + step, std::max(1, viewport->get_height()));
      }
      point.y = std::clamp(point.y, 0, std::max(0, this->document_height - step));
      this->set_selection(this->selection_anchor, point);
      this->scroll_selection_to_visible();
      e.consume();
      return;
    }
  }

  // The rows below the lazy measure frontier are not part of the content size
  // yet; measure them before the viewport clamps the new position.
  auto page_height = std::max(1, viewport->get_height());
  auto ensure_scroll_target = [&](int target_y) {
    this->ensure_measured_below(target_y, page_height);
  };

  switch (e.get_key_code()) {
    case KeyEvent::VK_UP:
      viewport->set_view_position(position.x, position.y - step);
      break;
    case KeyEvent::VK_DOWN:
      ensure_scroll_target(position.y + step);
      viewport->set_view_position(position.x, position.y + step);
      break;
    case KeyEvent::VK_PAGE_UP:
      viewport->set_view_position(position.x, position.y - page);
      break;
    case KeyEvent::VK_PAGE_DOWN:
      ensure_scroll_target(position.y + page);
      viewport->set_view_position(position.x, position.y + page);
      break;
    case KeyEvent::VK_HOME:
      viewport->set_view_position(position.x, 0);
      break;
    case KeyEvent::VK_END:
      // The end is only known after measuring every block; like Ctrl+End in
      // a text area, the explicit jump pays for the full scan. The jump alone
      // does not opt in to following the tail.
      this->measure_all();
      this->refresh_view_size();
      viewport->set_view_position(position.x, viewport->get_view_size().height);
      break;
    default:
      return;
  }
  e.consume();
}

void MarkdownView::on_key_typed(KeyEvent &e) {
  switch (e.get_key_char().get_code()) {
    case 0x01:
      select_all();
      e.consume();
      break;
    case 0x03:
      copy();
      e.consume();
      break;
    default:
      break;
  }
}

std::shared_ptr<Viewport> MarkdownView::get_viewport() const {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto viewport = std::dynamic_pointer_cast<Viewport>(parent)) {
      // Only the viewport that scrolls this view owns its position; a nested
      // MarkdownView must not move an unrelated ancestor viewport.
      return viewport->get_view().get() == this ? viewport : nullptr;
    }
  }
  return { };
}

void MarkdownView::notify_window() {
  if (auto pane = find_scroll_pane()) {
    pane->revalidate();
  }
}

int MarkdownView::line_height() const {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_line_height());
  }
  return 1;
}

int MarkdownView::cell_width() const {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_char_width('M'));
  }
  return 1;
}

void MarkdownView::viewport_changed() {
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  auto page = std::max(1, viewport->get_height());
  auto position = std::max(0, viewport->get_view_position().y);
  // Measure the band the view is about to show (and its window margin) before
  // deciding whether the materialized window still covers it.
  this->ensure_measured_below(position, page);
  if (this->preserved_bottom > 0 and position + page <= this->document_height) {
    this->preserved_bottom = 0;
    this->refresh_view_size();
  }
  // A maximized child's bounds follow the viewport rect, so a resized extent
  // needs a re-render even when the document window still covers it.
  if (not window_covers(position, page) or this->maximized_block) {
    this->window_valid = false;
    revalidate();
  }
  fire_event<ChangeEvent>(shared_from_this());
}

void MarkdownView::scrollable_prepare_wheel_scroll(Rectangle const &visible_rect, Orientation orientation, int amount) {
  if (orientation != Orientation::VERTICAL or amount <= 0 or this->maximized_block) {
    return;
  }
  this->ensure_measured_below(std::max(0, visible_rect.y) + amount, visible_rect.height);
}

void MarkdownView::add_notify() {
  // Reparenting changes whether a viewport owns this view (or which one), so
  // the current window may be the wrong one: re-render for the new parent.
  this->window_valid = false;
  revalidate();
  if (auto window = get_containing_window()) {
    this->key_forwarder = std::make_shared<MarkdownViewKeyForwarder>(std::static_pointer_cast<MarkdownView>(shared_from_this()));
    window->add_listener(this->key_forwarder);
  }
  if (auto viewport = get_viewport()) {
    this->scroll_viewport = viewport;
    viewport->add_listener(this->viewport_listener);
  }
  base::add_notify();
}

void MarkdownView::remove_notify() {
  release_maximized_block();
  set_hovered_link({ });
  if (auto viewport = this->scroll_viewport.lock()) {
    viewport->remove_listener(this->viewport_listener);
  }
  this->scroll_viewport.reset();
  if (auto window = get_containing_window(); window and this->key_forwarder) {
    window->remove_listener(this->key_forwarder);
  }
  this->key_forwarder.reset();
  base::remove_notify();
}

// ---- Scrollable ------------------------------------------------------------

Dimension MarkdownView::get_preferred_scrollable_viewport_size() const {
  return { 80 * cell_width(), 24 * line_height() };
}

int MarkdownView::get_scrollable_unit_increment(Rectangle const &, Orientation orientation) const {
  return orientation == Orientation::VERTICAL ? line_height() : cell_width();
}

int MarkdownView::get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const {
  auto length = orientation == Orientation::VERTICAL ? visible_rect.height : visible_rect.width;
  auto unit = get_scrollable_unit_increment(visible_rect, orientation);
  return std::max(1, length - unit);
}

bool MarkdownView::get_scrollable_tracks_viewport_width() const {
  return true;
}

bool MarkdownView::get_scrollable_tracks_viewport_width(int) const {
  return true;
}

bool MarkdownView::get_scrollable_tracks_viewport_height() const {
  return false;
}

}
