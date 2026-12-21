#include <tui++/markdown/EmbedPlugin.h>

#include "EmbedView.h"

#include <tui++/Component.h>
#include <tui++/Dimension.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/markdown/Markdown.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace tui::markdown {

namespace {

std::string_view first_word(std::string_view info) {
  auto const start = info.find_first_not_of(" \t");
  if (start == std::string_view::npos) {
    return { };
  }
  auto const end = info.find_first_of(" \t", start);
  return info.substr(start, end == std::string_view::npos ? info.size() - start : end - start);
}

bool equals_ignore_case(std::string_view first, std::string_view second) {
  if (first.size() != second.size()) {
    return false;
  }
  for (auto i = std::size_t { 0 }; i < first.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(first[i])) != std::tolower(static_cast<unsigned char>(second[i]))) {
      return false;
    }
  }
  return true;
}

int positive_int(std::string const &text, int fallback) {
  auto value = 0;
  auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc { } or end != text.data() + text.size() or value <= 0) {
    return fallback;
  }
  return std::min(value, 10000);
}

struct EmbedBlockOptions {
  std::string source;
  std::string title;
  int height_rows = 10;
  int width_columns = 0;
};

// Parses the fence info after the `embed` word: `key=value` tokens for
// height, width and title, and the first positional token as the source. A
// quoted title keeps its spaces.
EmbedBlockOptions parse_options(Block const &block) {
  auto result = EmbedBlockOptions { };
  auto const info = std::string_view(block.info);
  auto cursor = info.find_first_not_of(" \t");
  if (cursor != std::string_view::npos) {
    auto const end = info.find_first_of(" \t", cursor);
    cursor = end == std::string_view::npos ? info.size() : end;
  }
  while (cursor < info.size()) {
    cursor = info.find_first_not_of(" \t", cursor);
    if (cursor == std::string_view::npos) {
      break;
    }
    auto key = std::string { };
    while (cursor < info.size() and info[cursor] != '=' and info[cursor] != ' ' and info[cursor] != '\t') {
      key += info[cursor++];
    }
    if (key.empty()) {
      ++cursor;
      continue;
    }
    if (cursor >= info.size() or info[cursor] != '=') {
      if (result.source.empty()) {
        result.source = std::move(key);
      }
      continue;
    }
    ++cursor;
    auto value = std::string { };
    if (cursor < info.size() and info[cursor] == '"') {
      ++cursor;
      while (cursor < info.size() and info[cursor] != '"') {
        value += info[cursor++];
      }
      if (cursor < info.size()) {
        ++cursor;
      }
    } else {
      while (cursor < info.size() and info[cursor] != ' ' and info[cursor] != '\t') {
        value += info[cursor++];
      }
    }
    if (key == "height") {
      result.height_rows = positive_int(value, result.height_rows);
    } else if (key == "width") {
      result.width_columns = positive_int(value, 0);
    } else if (key == "title") {
      result.title = std::move(value);
    }
  }
  return result;
}

std::string fence_body(Block const &block) {
  auto text = std::string { };
  for (auto const &line : block.code_lines) {
    text += line;
    text += '\n';
  }
  return text;
}

class EmbedContent final: public BlockContent {
  Block const *block = nullptr;
  std::string title;
  std::string source;
  std::string body;
  int height_rows = 10;
  int width_columns = 0;
  EmbedOptions options;
  std::shared_ptr<EmbedState> state = std::make_shared<EmbedState>();

public:
  EmbedContent(Block const *block, EmbedBlockOptions parsed, std::string body, EmbedOptions options) :
      block(block),
      title(std::move(parsed.title)),
      source(std::move(parsed.source)),
      body(std::move(body)),
      height_rows(parsed.height_rows),
      width_columns(parsed.width_columns),
      options(std::move(options)) {
  }

  Dimension get_preferred_size(int available_width) const override {
    auto const metrics = screen.get_text_metrics();
    auto const line_height = metrics ? std::max(1, metrics->get_line_height()) : 1;
    auto const char_width = metrics ? std::max(1, metrics->get_char_width('M')) : 1;
    // EmbedView.Border is a single-line LineBorder: one unit on each side,
    // plus the caption row above the content rows.
    constexpr auto border = 1;
    auto width = std::max(1, available_width);
    if (this->width_columns > 0) {
      width = std::min(width, this->width_columns * char_width + 2 * border);
    }
    auto const height = this->height_rows * line_height + line_height + 2 * border;
    return { width, height };
  }

  std::shared_ptr<Component> create_view() const override {
    return make_component<EmbedView>(this->block, this->title, this->source, this->body, this->state, this->options);
  }
};

class EmbedPlugin final: public BlockPlugin {
  EmbedOptions options;

public:
  explicit EmbedPlugin(EmbedOptions options) :
      options(std::move(options)) {
  }

  bool handles(Block const &block) const override {
    if (block.kind != Block::Kind::CODE) {
      return false;
    }
    return equals_ignore_case(first_word(block.info), "embed");
  }

  std::shared_ptr<BlockContent const> parse(Block const &block) const override {
    auto parsed = parse_options(block);
    auto body = parsed.source.empty() ? fence_body(block) : std::string { };
    return std::make_shared<EmbedContent>(&block, std::move(parsed), std::move(body), this->options);
  }
};

}

std::shared_ptr<BlockPlugin> create_embed_plugin(EmbedOptions options) {
  return std::make_shared<EmbedPlugin>(std::move(options));
}

}
