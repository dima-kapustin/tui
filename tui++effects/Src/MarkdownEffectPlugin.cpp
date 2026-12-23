#include <tui++/effects/MarkdownPlugin.h>

#include <tui++/CharIterator.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/effects/EffectManager.h>
#include <tui++/effects/Order.h>
#include <tui++/effects/Plugins.h>
#include <tui++/effects/TextEffectView.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/markdown/Markdown.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::effects {

namespace {

constexpr auto DEFAULT_DURATION_MS = 1200;
constexpr auto MAX_DURATION_MS = 60000;

std::string lower_ascii(std::string_view text) {
  auto result = std::string { };
  result.reserve(text.size());
  for (auto ch : text) {
    result += ch >= 'A' and ch <= 'Z' ? char(ch - 'A' + 'a') : ch;
  }
  return result;
}

std::string normalized_option(std::string_view text) {
  auto result = std::string { };
  result.reserve(text.size());
  for (auto ch : text) {
    auto folded = ch >= 'A' and ch <= 'Z' ? char(ch - 'A' + 'a') : ch;
    result += folded == '-' ? '_' : folded;
  }
  return result;
}

bool equals_ignore_case(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  auto fold = [](char ch) {
    return ch >= 'A' and ch <= 'Z' ? char(ch - 'A' + 'a') : ch;
  };
  for (auto i = std::size_t { 0 }; i != left.size(); ++i) {
    if (fold(left[i]) != fold(right[i])) {
      return false;
    }
  }
  return true;
}

std::string_view first_word(std::string_view info) {
  auto const start = info.find_first_not_of(" \t");
  if (start == std::string_view::npos) {
    return { };
  }
  auto const end = info.find_first_of(" \t", start);
  return info.substr(start, end == std::string_view::npos ? info.size() - start : end - start);
}

std::optional<Order> parse_order(std::string_view value) {
  auto const name = normalized_option(value);
  if (name == "left_to_right") {
    return Order::LEFT_TO_RIGHT;
  }
  if (name == "right_to_left") {
    return Order::RIGHT_TO_LEFT;
  }
  if (name == "top_to_bottom") {
    return Order::TOP_TO_BOTTOM;
  }
  if (name == "bottom_to_top") {
    return Order::BOTTOM_TO_TOP;
  }
  if (name == "diagonal_top_left") {
    return Order::DIAGONAL_TOP_LEFT;
  }
  if (name == "diagonal_top_right") {
    return Order::DIAGONAL_TOP_RIGHT;
  }
  if (name == "diagonal_bottom_left") {
    return Order::DIAGONAL_BOTTOM_LEFT;
  }
  if (name == "diagonal_bottom_right") {
    return Order::DIAGONAL_BOTTOM_RIGHT;
  }
  if (name == "center_out") {
    return Order::CENTER_OUT;
  }
  if (name == "center_in") {
    return Order::CENTER_IN;
  }
  if (name == "random") {
    return Order::RANDOM;
  }
  return std::nullopt;
}

int positive_int(std::string_view text, int fallback) {
  auto value = 0;
  auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc { } or end != text.data() + text.size() or value <= 0) {
    return fallback;
  }
  return std::min(value, MAX_DURATION_MS);
}

std::uint64_t parse_seed(std::string_view text, std::uint64_t fallback) {
  auto value = std::uint64_t { };
  auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc { } or end != text.data() + text.size()) {
    return fallback;
  }
  return value;
}

struct EffectBlockOptions {
  std::string effect;
  Order order = Order::LEFT_TO_RIGHT;
  int duration_ms = DEFAULT_DURATION_MS;
  std::uint64_t seed = 0;
};

EffectBlockOptions parse_options(markdown::Block const &block) {
  auto result = EffectBlockOptions { };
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
    auto const end = info.find_first_of(" \t", cursor);
    auto const token = info.substr(cursor, end == std::string_view::npos ? info.size() - cursor : end - cursor);
    cursor = end == std::string_view::npos ? info.size() : end;
    auto const equals = token.find('=');
    if (equals == std::string_view::npos) {
      if (result.effect.empty()) {
        result.effect = lower_ascii(token);
      }
      continue;
    }
    auto const key = normalized_option(token.substr(0, equals));
    auto const value = token.substr(equals + 1);
    if (key == "order") {
      if (auto order = parse_order(value)) {
        result.order = *order;
      }
    } else if (key == "duration") {
      result.duration_ms = positive_int(value, result.duration_ms);
    } else if (key == "seed") {
      result.seed = parse_seed(value, result.seed);
    }
  }
  return result;
}

bool known_effect(std::string_view name) {
  auto const names = text_effect_names();
  return std::find(names.begin(), names.end(), name) != names.end();
}

int line_columns(std::string_view line) {
  auto columns = 0;
  for (auto &&ch : to_chars(line)) {
    columns += std::max(1, ch.glyph_width());
  }
  return columns;
}

CellGrid make_grid(std::vector<std::string> const &lines, int columns) {
  auto grid = CellGrid { columns, int(lines.size()) };
  for (auto row = 0; row < int(lines.size()); ++row) {
    grid.set_text(0, row, lines[std::size_t(row)]);
  }
  return grid;
}

class MarkdownEffectView final: public TextEffectView {
  std::string effect_name;
  Order order = Order::LEFT_TO_RIGHT;
  int duration_ms = DEFAULT_DURATION_MS;
  std::uint64_t seed = 0;
  bool started = false;

public:
  void configure(EffectBlockOptions const &options, CellGrid grid) {
    this->effect_name = options.effect;
    this->order = options.order;
    this->duration_ms = options.duration_ms;
    this->seed = options.seed;
    set_grid(std::move(grid));
    apply_foreground();
  }

  void update_ui() override {
    TextEffectView::update_ui();
    if (EffectManager::single->is_running(this)) {
      EffectManager::single->stop(this);
      this->started = false;
    }
    apply_foreground();
  }

  void add_notify() override {
    TextEffectView::add_notify();
    apply_foreground();
  }

  void paint(Graphics &g) override {
    if (not this->started and is_showing()) {
      this->started = start_effect();
    }
    TextEffectView::paint(g);
  }

protected:
  void remove_notify() override {
    EffectManager::single->stop(this);
    this->started = false;
    TextEffectView::remove_notify();
  }

private:
  void apply_foreground() {
    auto color = std::optional<Color> { };
    if (auto parent = get_parent()) {
      color = parent->get_foreground_color();
    }
    if (not color) {
      color = laf::LookAndFeel::get<std::optional<Color>>("MarkdownView.ForegroundColor");
    }
    if (not color) {
      return;
    }
    auto &grid = get_grid();
    auto changed = false;
    for (auto row = 0; row < grid.get_rows(); ++row) {
      for (auto column = 0; column < grid.get_columns(); ++column) {
        auto &cell = grid.at(column, row);
        if (cell.is_empty() or cell.foreground == color) {
          continue;
        }
        cell.foreground = color;
        changed = true;
      }
    }
    if (changed) {
      repaint();
    }
  }

  bool start_effect() {
    auto request = EffectRequest { };
    request.effect = this->effect_name;
    request.targets.push_back(this->shared_from_this());
    request.duration = std::chrono::milliseconds { this->duration_ms };
    request.easing = Easing::LINEAR;
    request.settings = CellEffectOptions { this->order, this->seed };
    if (EffectManager::single->run(request)) {
      return true;
    }
    for (auto const &plugin : create_text_effect_plugins()) {
      if (not plugin->handles(request.effect)) {
        continue;
      }
      EffectManager::single->add_plugin(plugin);
      return EffectManager::single->run(std::move(request));
    }
    return false;
  }
};

class EffectContent final: public markdown::BlockContent {
  std::vector<std::string> lines;
  int columns = 0;
  EffectBlockOptions options;

public:
  EffectContent(std::vector<std::string> lines, int columns, EffectBlockOptions options) :
      lines(std::move(lines)), columns(columns), options(std::move(options)) {
  }

  Dimension get_preferred_size(int available_width) const override {
    auto const metrics = screen.get_text_metrics();
    auto const cell_width = metrics ? std::max(1, metrics->get_char_width('M')) : 1;
    auto const line_height = metrics ? std::max(1, metrics->get_line_height()) : 1;
    auto const width = std::min(this->columns * cell_width, std::max(1, available_width));
    auto const height = std::max(1, int(this->lines.size())) * line_height;
    return { width, height };
  }

  std::shared_ptr<Component> create_view() const override {
    auto view = make_component<MarkdownEffectView>();
    view->configure(this->options, make_grid(this->lines, this->columns));
    return view;
  }
};

class EffectFencePlugin final: public markdown::BlockPlugin {
public:
  bool handles(markdown::Block const &block) const override {
    return block.kind == markdown::Block::Kind::CODE and equals_ignore_case(first_word(block.info), "effect");
  }

  std::shared_ptr<markdown::BlockContent const> parse(markdown::Block const &block) const override {
    auto const options = parse_options(block);
    if (not known_effect(options.effect) or block.code_lines.empty()) {
      return { };
    }
    auto columns = 0;
    for (auto const &line : block.code_lines) {
      columns = std::max(columns, line_columns(line));
    }
    if (columns <= 0) {
      return { };
    }
    return std::make_shared<EffectContent>(block.code_lines, columns, options);
  }
};

}

std::shared_ptr<markdown::BlockPlugin> create_markdown_effect_plugin() {
  return std::make_shared<EffectFencePlugin>();
}

}
