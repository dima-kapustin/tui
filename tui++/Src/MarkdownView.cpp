#include <tui++/MarkdownView.h>

#include <tui++/Border.h>
#include <tui++/Graphics.h>
#include <tui++/Image.h>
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

  void key_typed(KeyEvent &) override {
  }
};

namespace {

std::string glyph(Char const &c) {
  return std::string(std::string_view(c));
}

// A heading title or table title is one plain line; a hard break becomes a
// space so the flattened text never carries a newline.
std::string flattened(std::vector<markdown::Span> const &spans) {
  auto text = std::string { };
  for (auto const &span : spans) {
    for (auto c : span.text) {
      text += c == '\n' ? ' ' : c;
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
  MarkdownView &view;
  TextMetrics const &metrics;
  int line_height;
  int char_width;
  std::vector<MarkdownView::BlockLayout> &records;
  std::vector<Rectangle> &quote_bars;
  int y = 0;

  static std::vector<MarkdownView::VisualLine> wrap(std::vector<markdown::Span> const &spans, int max_width, TextMetrics const &metrics, bool enabled);

  void blocks(std::vector<markdown::Block> const &blocks, int left, int width, bool spaced);
  void block(markdown::Block const &block, int left, int width);
  void text(markdown::Block const &block, int marker_left, int text_left, int width, int heading_level, std::string marker, TextMetrics const &metrics);
  void list(markdown::Block const &block, int left, int width);
  void quote(markdown::Block const &block, int left, int width);
  void code(markdown::Block const &block, int left, int width);
  void table_block(markdown::Block const &block, int left, int width);
  void image_block(markdown::Block const &block, int left, int width);
};

void MarkdownViewLayout::blocks(std::vector<markdown::Block> const &blocks, int left, int width, bool spaced) {
  for (auto i = size_t { 0 }; i < blocks.size(); ++i) {
    if (spaced and i > 0) {
      this->y += this->line_height;
    }
    block(blocks[i], left, width);
  }
}

void MarkdownViewLayout::block(markdown::Block const &block, int left, int width) {
  switch (block.kind) {
    case markdown::Block::Kind::PARAGRAPH:
      text(block, left, left, width, 0, { }, this->metrics);
      return;
    case markdown::Block::Kind::HEADING: {
      auto level = std::clamp(block.level, 1, 6);
      // A heading is an element of the document: no `#` marker is laid out and
      // its style carries the level, so the text starts at the block's left
      // edge and the level's font measures it.
      auto heading = screen.get_text_metrics(this->view.get_heading_style(level).font);
      text(block, left, left, width, level, { }, heading ? *heading : this->metrics);
      return;
    }
    case markdown::Block::Kind::CODE:
      code(block, left, width);
      return;
    case markdown::Block::Kind::QUOTE:
      quote(block, left, width);
      return;
    case markdown::Block::Kind::LIST:
      list(block, left, width);
      return;
    case markdown::Block::Kind::ITEM:
      text(block, left, left, width, 0, { }, this->metrics);
      blocks(block.children, left, width, false);
      return;
    case markdown::Block::Kind::RULE:
      this->records.push_back(MarkdownView::BlockLayout {
          &block, MarkdownView::BlockLayout::Kind::RULE, this->y, this->line_height,
          left, left, std::max(1, width), 0, 0, { } });
      this->y += this->line_height;
      return;
    case markdown::Block::Kind::TABLE:
      table_block(block, left, width);
      return;
    case markdown::Block::Kind::IMAGE:
      image_block(block, left, width);
      return;
  }
}

void MarkdownViewLayout::text(markdown::Block const &block, int marker_left, int text_left, int width, int heading_level, std::string marker, TextMetrics const &metrics) {
  auto wrapped = wrap(block.spans, width, metrics, true);
  auto step = std::max(1, metrics.get_line_height());
  auto height = int(wrapped.size()) * step;
  this->records.push_back(MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::TEXT, this->y, height,
      marker_left, text_left, width, 0, heading_level, std::move(marker) });
  this->y += height;
}

void MarkdownViewLayout::list(markdown::Block const &block, int left, int width) {
  auto index = 0;
  for (auto const &item : block.children) {
    if (item.kind != markdown::Block::Kind::ITEM) {
      this->block(item, left, width);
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

    auto marker_width = this->metrics.get_width(marker);
    auto text_left = left + marker_width;
    auto text_width = std::max(1, width - marker_width);
    text(item, left, text_left, text_width, 0, std::move(marker), this->metrics);
    if (not item.children.empty()) {
      blocks(item.children, text_left, text_width, false);
    }
    ++index;
  }
}

void MarkdownViewLayout::quote(markdown::Block const &block, int left, int width) {
  // The quote bar is a line: its stroke decides how much room it occupies, the
  // same mapping a Border uses. The content keeps one cell of air beside it.
  auto border = laf::LookAndFeel::get_border(&this->view, "MarkdownView.QuoteBar");
  auto bar = border ? std::max(0, border->get_border_insets(this->view).left) : 0;
  auto content_left = left + bar + this->char_width;
  auto content_width = std::max(1, width - bar - this->char_width);
  auto start = this->y;
  blocks(block.children, content_left, content_width, true);
  this->quote_bars.push_back(Rectangle { left, start, bar, std::max(0, this->y - start) });
}

void MarkdownViewLayout::code(markdown::Block const &block, int left, int width) {
  auto count = std::max<size_t>(1, block.code_lines.size());
  auto height = int(count) * this->line_height;
  this->records.push_back(MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::CODE, this->y, height,
      left, left, std::max(1, width), 0, 0, { } });
  this->y += height;
}

void MarkdownViewLayout::table_block(markdown::Block const &block, int left, int width) {
  auto table = this->view.make_table(block);
  table->fit_to_width(std::max(1, width));
  auto preferred = table->get_preferred_size();
  auto placed_width = std::max(1, preferred.width);
  auto placed_height = std::max(1, preferred.height);
  this->records.push_back(MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::TABLE, this->y, placed_height,
      left, left, std::max(1, width), placed_width, 0, { } });
  this->y += placed_height;
}

void MarkdownViewLayout::image_block(markdown::Block const &block, int left, int width) {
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
  this->records.push_back(MarkdownView::BlockLayout {
      &block, MarkdownView::BlockLayout::Kind::IMAGE, this->y, size.height,
      left, left, std::max(1, width), size.width, 0, { } });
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
  };

  auto atoms = std::vector<Atom> { };
  for (auto const &span : spans) {
    if (span.text == "\n") {
      atoms.push_back(Atom { { "\n" }, Attributes::NONE, false, { }, 0, false, true });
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
          atoms.push_back(Atom { " ", span.attributes, span.code, span.link, metrics.get_char_width(' '), true, false });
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
      atoms.push_back(Atom { std::move(text), span.attributes, span.code, span.link, width, space, false });
      at += length;
    }
  }

  auto lines = std::vector<MarkdownView::VisualLine> { };
  auto current = MarkdownView::VisualLine { };
  auto line_width = 0;

  auto append = [&](Atom const &atom) {
    if (not current.spans.empty()) {
      auto &last = current.spans.back();
      if (last.attributes == atom.attributes and last.code == atom.code and last.link == atom.link) {
        last.text += atom.text;
        last.width += atom.width;
        line_width += atom.width;
        return;
      }
    }
    current.spans.push_back(MarkdownView::VisualSpan { line_width, atom.width, atom.text, atom.attributes, atom.code, atom.link });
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
    auto base_background = g.get_background_color();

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
        if (span.code) {
          g.set_background_color(code_background);
          g.fill_rect(x, y, span.width, step);
          g.set_background_color(base_background);
        }
        auto foreground = base_foreground;
        if (span.code) {
          foreground = code_foreground;
        }
        if (span.link) {
          foreground = link_foreground;
        }
        g.set_foreground_color(foreground);
        auto attributes = span.attributes;
        if (span.link) {
          attributes |= Attribute::UNDERLINE;
        }
        if (span.link and this->hovered_link and span.link->get_uri() == *this->hovered_link) {
          attributes |= Attribute::INVERSE;
        }
        g.set_hyperlink(span.link);
        g.draw_string(span.text, x, y, attributes);
        g.set_hyperlink(std::shared_ptr<Hyperlink const> { });
      }
      y += step;
    }
  }
};

class MarkdownTable final: public Table {
public:
  // Called with the target of a link clicked in a cell; the view filters
  // javascript: targets.
  std::function<void(std::string const &)> on_link;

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
  void on_mouse_pressed(MousePressEvent &e) override {
    if (e.id == MousePressEvent::MOUSE_PRESSED and e.button == MouseEvent::LEFT_BUTTON) {
      this->pressed_link = link_at(e.x, e.y);
      if (not this->pressed_link.empty()) {
        activate(e.x, e.y);
        e.consume();
        return;
      }
    }
    this->pressed_link.clear();
    Table::on_mouse_pressed(e);
  }

  void on_mouse_clicked(MouseClickEvent &e) override {
    auto clicked = link_at(e.x, e.y);
    if (not this->pressed_link.empty() and clicked == this->pressed_link) {
      this->pressed_link.clear();
      e.consume();
      return;
    }
    this->pressed_link.clear();
    if (e.button == MouseEvent::LEFT_BUTTON and activate(e.x, e.y)) {
      e.consume();
      return;
    }
    Table::on_mouse_clicked(e);
  }

private:
  bool activate(int x, int y) {
    auto link = std::string { link_at(x, y) };
    if (link.empty()) {
      return false;
    }
    if (this->on_link) {
      this->on_link(link);
    }
    return true;
  }

  std::string pressed_link;
};

}

MarkdownView::MarkdownView() {
  this->viewport_listener = [this](ChangeEvent &) {
    viewport_changed();
  };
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
  if (not block) {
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
  this->measure_upto(std::numeric_limits<int>::max(), index);
  this->refresh_view_size();
  auto y = block_y(*block);
  if (not y) {
    return;
  }
  viewport->set_view_position(viewport->get_view_position().x, *y);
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
  add_listener(MouseClickEvent::MOUSE_CLICKED, [this](MouseClickEvent &e) {
    on_mouse_clicked(e);
  });
  add_listener([this](MouseMoveEvent &e) {
    on_mouse_moved(e);
  });
  add_listener({ MouseOverEvent::MOUSE_ENTERED, MouseOverEvent::MOUSE_EXITED }, [this](MouseOverEvent &e) {
    on_mouse_exited(e);
  });
}

void MarkdownView::update_ui() {
  base::update_ui();
  for (auto const &entry : this->window_tables) {
    entry.second->set_background_color(get_background_color());
  }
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
  // The records point into the stream's blocks: drop them before the old
  // document dies.
  this->block_layouts.clear();
  this->block_ranges.clear();
  this->quote_bar_layouts.clear();
  this->lines.clear();
  this->quote_bars.clear();
  this->link_hits.clear();
  this->images.clear();
  this->stream.reset(std::move(markdown));
  this->document_height = 1;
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

void MarkdownView::set_base_path(std::string base_path) {
  this->base_path = std::move(base_path);
  this->layout_valid = false;
  this->layout_width = -1;
  this->window_valid = false;
  revalidate();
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
  table->set_cell_renderer(std::move(renderer));
  table->on_link = [this](std::string const &uri) {
    if (this->on_link_activated and not is_javascript(uri)) {
      this->on_link_activated(uri);
    }
  };
  // The table is the pointer's target inside its bounds, so it forwards the
  // hover state to the view for the pointer shape.
  auto *table_ptr = table.get();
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
  auto const width = std::max(1, this->layout_width);
  auto const step = std::max(1, this->layout_metrics->get_line_height());
  auto layout = MarkdownViewLayout { *this, *this->layout_metrics, step, std::max(1, this->layout_metrics->get_char_width('M')), this->block_layouts, this->quote_bar_layouts };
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
    auto const start = index == 0 ? 0 : y + step;
    if (not force and start >= target_y) {
      break;
    }
    force = false;
    layout.y = start;
    auto const first_record = this->block_layouts.size();
    auto const first_bar = this->quote_bar_layouts.size();
    layout.block(blocks[index], 0, width);
    y = layout.y;
    this->block_ranges.push_back(BlockRange {
        start, y, first_record, this->block_layouts.size(), first_bar, this->quote_bar_layouts.size() });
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
  if (not this->auto_scroll_active or this->following) {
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
  viewport->set_view_position(position.x, std::max(0, this->document_height));
  this->following = false;
}

void MarkdownView::truncate_measure(std::size_t first_block) {
  if (first_block >= this->block_ranges.size()) {
    return;
  }
  // A table child belongs to the records being dropped: the re-parse may
  // destroy or reuse its block object, so it cannot survive the truncation.
  for (auto index = this->block_ranges[first_block].record_begin; index < this->block_layouts.size(); ++index) {
    auto const &record = this->block_layouts[index];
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
  auto const height = std::max(1, this->document_height);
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
  for (auto &entry : this->window_tables) {
    auto &table = entry.second;
    if (table->is_focus_owner()) {
      request_focus(FocusEvent::Cause::ACTIVATION);
    }
    remove(table);
  }
  this->window_tables.clear();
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
  this->link_hits.clear();
  this->images.clear();

  auto const &metrics = *this->layout_metrics;
  auto step = std::max(1, metrics.get_line_height());
  auto needed_tables = std::unordered_set<markdown::Block const *> { };
  auto table_records = std::vector<BlockLayout const *> { };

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
      switch (record.kind) {
        case BlockLayout::Kind::TEXT: {
          // A heading's own font may be larger than the document's; the
          // measure pass used the same metrics, so the line step and the
          // wrapping match the recorded height.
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
            auto line = VisualLine { };
            line.y = line_y;
            line.left = record.left;
            line.width = marker_width + wrapped_line.width;
            line.step = text_step;
            line.heading = record.heading;
            if (line_index == 0) {
              line.marker = record.marker;
            }
            for (auto &span : wrapped_line.spans) {
              span.x += record.text_left;
              if (span.link) {
                this->link_hits.push_back(LinkHit { { span.x, line_y, std::max(1, span.width), text_step }, span.link });
              }
            }
            line.spans = std::move(wrapped_line.spans);
            this->lines.push_back(std::move(line));
          }
          break;
        }
        case BlockLayout::Kind::CODE: {
          auto count = std::max<size_t>(1, record.source->code_lines.size());
          auto code_first = top > record.y ? size_t((top - record.y) / step) : 0;
          auto code_last = bottom > record.y ? size_t((bottom - record.y + step - 1) / step) : 0;
          code_last = std::min(code_last, count);
          for (auto code_index = code_first; code_index < code_last; ++code_index) {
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
            if (code_index < record.source->code_lines.size()) {
              auto text = code_text(record.source->code_lines[code_index]);
              line.spans.push_back(VisualSpan { record.left, metrics.get_width(text), std::move(text), Attributes::NONE, true, { } });
            }
            this->lines.push_back(std::move(line));
          }
          break;
        }
        case BlockLayout::Kind::RULE: {
          auto line = VisualLine { };
          line.y = record.y;
          line.left = record.left;
          line.width = record.width;
          line.step = step;
          line.rule = true;
          this->lines.push_back(std::move(line));
          break;
        }
        case BlockLayout::Kind::TABLE:
          needed_tables.insert(record.source);
          table_records.push_back(&record);
          break;
        case BlockLayout::Kind::IMAGE:
          this->images.push_back(ImagePlacement {
              load_image(record.source->image_path), { record.left, record.y, record.placed_width, record.height }, record.source->image_alt });
          break;
      }
    }
    for (auto bar_index = range->bar_begin; bar_index < range->bar_end; ++bar_index) {
      auto const &bar = this->quote_bar_layouts[bar_index];
      if (bar.y < bottom and bar.y + bar.height > top) {
        this->quote_bars.push_back(bar);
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
  if (not this->pressed_link.empty() and not link_visible(this->pressed_link)) {
    this->pressed_link.clear();
  }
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
    metrics = std::make_shared<CellTextMetrics>(Font { });
  }
  auto const metrics_changed = this->layout_metrics != metrics;
  if (not this->layout_valid or this->layout_width != width or metrics_changed) {
    // A new width or metric invalidates every recorded height; the visible
    // band is measured below and the rest on demand. Table children survive:
    // their blocks did not move, and the render refits them.
    this->block_layouts.clear();
    this->block_ranges.clear();
    this->quote_bar_layouts.clear();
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

bool MarkdownView::activate_link(int x, int y) {
  for (auto const &hit : this->link_hits) {
    if (not hit.bounds.contains(x, y)) {
      continue;
    }
    if (hit.link and not is_javascript(hit.link->get_uri()) and this->on_link_activated) {
      // The callback may replace the document, which drops this hit; the URI
      // has to outlive the call on its own.
      auto uri = hit.link->get_uri();
      this->on_link_activated(uri);
    }
    return true;
  }
  return false;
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
  if (e.id != MousePressEvent::MOUSE_PRESSED or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  this->pressed_link = find_link(e.x, e.y);
  if (this->pressed_link.empty()) {
    return;
  }
  activate_link(e.x, e.y);
  request_focus(FocusEvent::Cause::ACTIVATION);
  e.consume();
}

void MarkdownView::on_mouse_clicked(MouseClickEvent &e) {
  request_focus(FocusEvent::Cause::ACTIVATION);
  // The press already activated this link; the click of the same gesture must
  // not call the program's callback a second time.
  auto clicked = find_link(e.x, e.y);
  if (not this->pressed_link.empty() and clicked == this->pressed_link) {
    this->pressed_link.clear();
    e.consume();
    return;
  }
  this->pressed_link.clear();
  if (activate_link(e.x, e.y)) {
    e.consume();
  }
}

void MarkdownView::on_mouse_moved(MouseMoveEvent &e) {
  set_hovered_link(find_link(e.x, e.y));
}

void MarkdownView::on_mouse_exited(MouseOverEvent &e) {
  if (e.type() == MouseOverEvent::MOUSE_EXITED) {
    this->pressed_link.clear();
    set_hovered_link({ });
  }
}

void MarkdownView::on_key_pressed(KeyEvent &e) {
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  auto position = viewport->get_view_position();
  auto visible = Rectangle { position.x, position.y, viewport->get_width(), viewport->get_height() };
  auto step = std::max(1, line_height());
  auto page = get_scrollable_block_increment(visible, Orientation::VERTICAL);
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
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
      pane->revalidate();
      return;
    }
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
  if (not window_covers(position, page)) {
    this->window_valid = false;
    revalidate();
  }
  fire_event<ChangeEvent>(shared_from_this());
}

void MarkdownView::scrollable_prepare_wheel_scroll(Rectangle const &visible_rect, Orientation orientation, int amount) {
  if (orientation != Orientation::VERTICAL or amount <= 0) {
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
