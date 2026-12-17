#include "MermaidInternal.h"

#include <tui++/graph/LayeredLayout.h>

#include <algorithm>
#include <cctype>
#include <cstdint>

namespace tui::mermaid::detail {

namespace {

bool is_space(char c) {
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}

// Splits `text` on `separator`, ignoring separators inside double quotes.
std::vector<std::string> split_outside_quotes(std::string_view text, char separator) {
  auto parts = std::vector<std::string> { };
  auto current = std::string { };
  auto quoted = false;
  for (auto c : text) {
    if (c == '"') {
      quoted = not quoted;
    }
    if (c == separator and not quoted) {
      parts.push_back(std::move(current));
      current.clear();
      continue;
    }
    current += c;
  }
  parts.push_back(std::move(current));
  return parts;
}

int hex_value(char c) {
  if (c >= '0' and c <= '9') {
    return c - '0';
  }
  if (c >= 'a' and c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' and c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

std::optional<int> parse_hex(std::string_view token) {
  if (token.size() != 7 or token[0] != '#') {
    return std::nullopt;
  }
  auto value = 0;
  for (auto i = 1; i < 7; ++i) {
    auto const digit = hex_value(token[std::size_t(i)]);
    if (digit < 0) {
      return std::nullopt;
    }
    value = value * 16 + digit;
  }
  return value;
}

std::optional<Color> named_color(std::string_view name) {
  struct Named {
    std::string_view name;
    std::uint8_t r, g, b;
  };
  static constexpr Named names[] = {
      { "black", 0, 0, 0 },       { "white", 255, 255, 255 }, { "red", 255, 0, 0 },
      { "green", 0, 128, 0 },     { "lime", 0, 255, 0 },      { "blue", 0, 0, 255 },
      { "yellow", 255, 255, 0 },  { "orange", 255, 165, 0 },  { "purple", 128, 0, 128 },
      { "gray", 128, 128, 128 },  { "grey", 128, 128, 128 },  { "silver", 192, 192, 192 },
      { "pink", 255, 192, 203 },  { "cyan", 0, 255, 255 },    { "teal", 0, 128, 128 },
      { "navy", 0, 0, 128 },      { "maroon", 128, 0, 0 },     { "olive", 128, 128, 0 },
      { "gold", 255, 215, 0 },    { "brown", 165, 42, 42 },    { "violet", 238, 130, 238 },
      { "indigo", 75, 0, 130 },   { "magenta", 255, 0, 255 },  { "coral", 255, 127, 80 },
  };
  for (auto const &entry : names) {
    if (name == entry.name) {
      return Color { entry.r, entry.g, entry.b };
    }
  }
  return std::nullopt;
}

} // namespace

std::string_view trim(std::string_view text) {
  while (not text.empty() and is_space(text.front())) {
    text.remove_prefix(1);
  }
  while (not text.empty() and is_space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

std::string_view first_token_of(std::string_view text) {
  auto const value = trim(text);
  auto const space = value.find_first_of(" \t");
  return space == std::string_view::npos ? value : value.substr(0, space);
}

std::string lower(std::string_view text) {
  auto result = std::string(text);
  for (auto &c : result) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return result;
}


std::string strip_quotes(std::string_view text) {
  auto const value = trim(text);
  if (value.size() >= 2 and value.front() == '"' and value.back() == '"') {
    return std::string(value.substr(1, value.size() - 2));
  }
  return std::string(value);
}

std::vector<std::string> split_commas(std::string_view text) {
  return split_outside_quotes(text, ',');
}

std::optional<Color> parse_color(std::string_view token) {
  auto const value = trim(token);
  if (value.empty() or value == "none" or value == "transparent") {
    return std::nullopt;
  }
  if (value.front() == '#') {
    if (value.size() == 4) {
      auto r = hex_value(value[1]);
      auto g = hex_value(value[2]);
      auto b = hex_value(value[3]);
      if (r < 0 or g < 0 or b < 0) {
        return std::nullopt;
      }
      return Color { std::uint8_t(r * 16 + r), std::uint8_t(g * 16 + g), std::uint8_t(b * 16 + b) };
    }
    if (auto rgb = parse_hex(value)) {
      return Color { std::uint8_t((*rgb >> 16) & 0xFF), std::uint8_t((*rgb >> 8) & 0xFF), std::uint8_t(*rgb & 0xFF) };
    }
    return std::nullopt;
  }
  if (value.starts_with("rgb(") and value.back() == ')') {
    auto inner = value.substr(4, value.size() - 5);
    auto parts = split_commas(inner);
    if (parts.size() == 3) {
      auto channel = [](std::string const &part) {
        auto const n = std::atoi(trim(part).data());
        return std::uint8_t(std::clamp(n, 0, 255));
      };
      return Color { channel(parts[0]), channel(parts[1]), channel(parts[2]) };
    }
    return std::nullopt;
  }
  auto const lowered = lower(value);
  if (auto named = named_color(lowered)) {
    return *named;
  }
  if (lowered.starts_with("rgb")) {
    return std::nullopt;
  }
  return std::nullopt;
}

std::string render_label(std::string_view text) {
  auto const value = trim(text);
  if (value.size() >= 2 and value.front() == '"' and value.back() == '"') {
    return std::string(value.substr(1, value.size() - 2));
  }
  // A markdown string ("`bold **x**`") drops its backticks.
  if (value.size() >= 2 and value.front() == '`' and value.back() == '`') {
    return std::string(value.substr(1, value.size() - 2));
  }
  auto result = std::string { };
  for (auto i = std::size_t { 0 }; i < value.size(); ++i) {
    if (value.substr(i).starts_with("<br/>") or value.substr(i).starts_with("<br />")) {
      result += '\n';
      i += value.substr(i).starts_with("<br/>") ? 4 : 5;
      continue;
    }
    if (value.substr(i).starts_with("<br>")) {
      result += '\n';
      i += 3;
      continue;
    }
    result += value[i];
  }
  return std::string(trim(result));
}

std::vector<std::string> wrap_label(std::string_view text, int width) {
  auto lines = std::vector<std::string> { };
  auto max_width = std::max(1, width);
  for (auto const &raw : split_outside_quotes(text, '\n')) {
    auto const line = trim(raw);
    if (line.empty()) {
      continue;
    }
    auto current = std::string { };
    auto current_width = 0;
    auto at = std::size_t { 0 };
    while (at < line.size()) {
      auto space = line.find(' ', at);
      auto const word = std::string_view(line).substr(at, space == std::string::npos ? std::string::npos : space - at);
      auto const word_width = graph_label_width(word, 0);
      if (current_width > 0 and current_width + 1 + word_width > max_width) {
        lines.push_back(std::move(current));
        current.clear();
        current_width = 0;
      }
      if (not current.empty()) {
        current += ' ';
        ++current_width;
      }
      current += word;
      current_width += word_width;
      if (space == std::string::npos) {
        break;
      }
      at = space + 1;
    }
    if (not current.empty()) {
      lines.push_back(std::move(current));
    }
  }
  return lines;
}

Source preprocess(std::string_view text) {
  auto source = Source { };
  auto raw = split_outside_quotes(text, '\n');
  // Frontmatter: a `---` line through the closing `---`, after any leading
  // blank or `%%` directive lines.
  auto start = std::size_t { 0 };
  auto first_content = std::size_t { 0 };
  while (first_content < raw.size()) {
    auto const content = trim(raw[first_content]);
    if (not content.empty() and not content.starts_with("%%")) {
      break;
    }
    ++first_content;
  }
  if (first_content < raw.size() and trim(raw[first_content]) == "---") {
    for (auto i = first_content + 1; i < raw.size(); ++i) {
      if (trim(raw[i]) == "---") {
        start = i + 1;
        break;
      }
    }
  }
  for (auto i = start; i < raw.size(); ++i) {
    auto line = raw[i];
    // A comment runs from `%%` to the end of the line outside double quotes.
    auto quoted = false;
    for (auto at = std::size_t { 0 }; at + 1 < line.size(); ++at) {
      if (line[at] == '"') {
        quoted = not quoted;
      } else if (not quoted and line[at] == '%' and line[at + 1] == '%') {
        line.erase(at);
        break;
      }
    }
    // Right-trim; leading indentation stays for the nesting grammars.
    while (not line.empty() and is_space(line.back())) {
      line.pop_back();
    }
    auto const trimmed = trim(line);
    if (trimmed.empty()) {
      continue;
    }
    if (trimmed.starts_with("accTitle") or trimmed.starts_with("accDescr")) {
      continue;
    }
    if (trimmed.starts_with("title ") or trimmed.starts_with("title\t")) {
      if (source.title.empty()) {
        source.title = std::string(trim(trimmed.substr(6)));
      }
      continue;
    }
    source.lines.push_back(line);
  }
  return source;
}

std::size_t add_node(graph::Graph &graph, std::string const &id, std::string const &label,
                     std::optional<graph::NodeShape> shape, std::optional<Color> color) {
  auto const index = graph.add_node(id, label);
  auto &node = graph.get_nodes()[index];
  if (shape) {
    node.shape = shape;
  }
  if (color) {
    node.color = color;
  }
  return index;
}

namespace {

struct Connector {
  GraphEdgeHead head = GraphEdgeHead::NONE;
  GraphEdgeHead tail = GraphEdgeHead::NONE;
  GraphEdgeLine line = GraphEdgeLine::SOLID;
};

// Decodes mermaid's flowchart connector spellings: `-->`, `---`, `-.->`,
// `==>`, `~~~`, optional `<`/`o`/`x` end markers on either side.
Connector decode_connector(std::string_view token) {
  auto result = Connector { };
  auto text = trim(token);
  if (text.empty()) {
    result.head = GraphEdgeHead::ARROW;
    return result;
  }
  auto leading_marker = [](std::string_view value) -> std::optional<GraphEdgeHead> {
    if (value.starts_with("<")) {
      return GraphEdgeHead::ARROW;
    }
    if (value.starts_with("o") and value.size() > 1 and (value[1] == '-' or value[1] == '.' or value[1] == '=' or value[1] == '~')) {
      return GraphEdgeHead::CIRCLE;
    }
    if (value.starts_with("x") and value.size() > 1 and (value[1] == '-' or value[1] == '.' or value[1] == '=' or value[1] == '~')) {
      return GraphEdgeHead::CROSS;
    }
    return std::nullopt;
  };
  auto trailing_marker = [](std::string_view value) -> std::optional<GraphEdgeHead> {
    if (value.ends_with(">")) {
      return GraphEdgeHead::ARROW;
    }
    if (value.size() > 1 and value.back() == 'o' and (value[value.size() - 2] == '-' or value[value.size() - 2] == '.' or value[value.size() - 2] == '=' or value[value.size() - 2] == '~')) {
      return GraphEdgeHead::CIRCLE;
    }
    if (value.size() > 1 and value.back() == 'x' and (value[value.size() - 2] == '-' or value[value.size() - 2] == '.' or value[value.size() - 2] == '=' or value[value.size() - 2] == '~')) {
      return GraphEdgeHead::CROSS;
    }
    return std::nullopt;
  };
  if (auto marker = leading_marker(text)) {
    result.tail = *marker;
    text.remove_prefix(1);
  }
  if (auto marker = trailing_marker(text)) {
    result.head = *marker;
    text.remove_suffix(1);
  }
  if (text.find('~') != std::string_view::npos) {
    result.line = GraphEdgeLine::INVISIBLE;
  } else if (text.find('=') != std::string_view::npos) {
    result.line = GraphEdgeLine::THICK;
  } else if (text.find('.') != std::string_view::npos) {
    result.line = GraphEdgeLine::DOTTED;
  }
  return result;
}

} // namespace

std::size_t add_edge(graph::Graph &graph, std::size_t from, std::size_t to, std::string_view connector,
                     std::string label) {
  auto const index = graph.add_edge(from, to, std::move(label));
  if (index == graph::Graph::npos) {
    return index;
  }
  auto const decoded = decode_connector(connector);
  auto &edge = graph.get_edges()[index];
  edge.head = decoded.head;
  edge.tail = decoded.tail;
  edge.line = decoded.line;
  return index;
}

void apply_color(graph::Graph &graph, std::string_view style, std::string const &node_id) {
  auto const index = graph.find_node(node_id);
  if (index == graph::Graph::npos) {
    return;
  }
  auto color = std::optional<Color> { };
  auto border = std::optional<Color> { };
  for (auto const &part : split_commas(style)) {
    auto const colon = part.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    auto const key = lower(trim(std::string_view(part).substr(0, colon)));
    auto const value = trim(std::string_view(part).substr(colon + 1));
    if (value.empty() or value == "none" or value == "transparent") {
      continue;
    }
    if (key == "fill" or key == "background-color" or key == "background" or key == "color") {
      if (auto parsed = parse_color(value)) {
        color = *parsed;
      }
    } else if (key == "stroke") {
      if (auto parsed = parse_color(value)) {
        border = *parsed;
      }
    }
  }
  auto &node = graph.get_nodes()[index];
  if (color) {
    node.color = *color;
  }
  if (border) {
    node.color = border;
  }
}

std::shared_ptr<GraphScene const> layout_graph(GraphResult result) {
  if (not result.ok or result.graph.get_nodes().empty()) {
    return { };
  }
  // An empty cluster would place a degenerate box; mermaid subgraphs collect
  // their nodes as they are parsed, so drop the ones that ended up empty.
  auto &clusters = result.graph.get_clusters();
  clusters.erase(std::remove_if(clusters.begin(), clusters.end(), [](graph::Cluster const &cluster) {
                   return cluster.nodes.empty();
                 }),
                 clusters.end());
  // Mermaid edges are theme-colored unless a linkStyle names a stroke, and
  // uncolored nodes take the themed GraphView palette at paint time.
  result.options.edge_color = graph::EdgeColorMode::NONE;
  auto layout = graph::LayeredLayout { };
  auto scene = layout.layout(result.graph, result.options);
  if (scene.nodes.empty()) {
    return { };
  }
  for (auto i = std::size_t { 0 }; i < scene.nodes.size(); ++i) {
    if (result.graph.get_nodes()[i].color) {
      continue;
    }
    scene.nodes[i].palette = int(i);
    scene.nodes[i].border_color.reset();
    scene.nodes[i].background_color.reset();
    scene.nodes[i].foreground_color.reset();
  }
  return std::make_shared<GraphScene const>(std::move(scene));
}

}
