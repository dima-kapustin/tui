#include "MermaidInternal.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace tui::mermaid::detail {

namespace {

bool is_id_char(char c) {
  auto const u = static_cast<unsigned char>(c);
  return std::isalnum(u) != 0 or u >= 0x80 or c == '_';
}

bool is_connector_char(char c) {
  return c == '-' or c == '.' or c == '=' or c == '~' or c == '<' or c == '>';
}

// Reads a node id; returns empty when the position is not an id start.
std::string_view read_id(std::string_view text, std::size_t &pos) {
  auto const start = pos;
  while (pos < text.size() and is_id_char(text[pos])) {
    ++pos;
  }
  return text.substr(start, pos - start);
}

struct ShapeSpec {
  std::string_view open;
  std::string_view close;
  graph::NodeShape shape;
};

// Longest openers first so `(((` wins over `((` and `(`.
constexpr ShapeSpec shape_specs[] = {
    { "(((", ")))", graph::NodeShape::CIRCLE },
    { "[[", "]]", graph::NodeShape::SQUARE },
    { "[(", ")]", graph::NodeShape::CYLINDER },
    { "((", "))", graph::NodeShape::CIRCLE },
    { "([", "])", graph::NodeShape::STADIUM },
    { "{{", "}}", graph::NodeShape::HEXAGON },
    { "[/", "/]", graph::NodeShape::PARALLELOGRAM },
    { "[\\", "\\]", graph::NodeShape::PARALLELOGRAM },
    { "[/", "\\]", graph::NodeShape::PARALLELOGRAM },
    { "[\\", "/]", graph::NodeShape::PARALLELOGRAM },
    { "[", "]", graph::NodeShape::SQUARE },
    { "(", ")", graph::NodeShape::ROUNDED },
    { "{", "}", graph::NodeShape::DIAMOND },
    { ">", "]", graph::NodeShape::PARALLELOGRAM },
};

struct NodeRef {
  std::string id;
  std::string label;
  std::optional<graph::NodeShape> shape;
};

// Reads one node reference (id and optional shape with its label). Returns
// false when no id starts at `pos`.
bool read_node(std::string_view text, std::size_t &pos, NodeRef &out) {
  while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
    ++pos;
  }
  auto const id = read_id(text, pos);
  if (id.empty()) {
    return false;
  }
  out = NodeRef { std::string(id), { }, std::nullopt };
  for (auto const &spec : shape_specs) {
    if (not text.substr(pos).starts_with(spec.open)) {
      continue;
    }
    auto const body_start = pos + spec.open.size();
    auto const close = text.find(spec.close, body_start);
    if (close == std::string_view::npos) {
      continue;
    }
    out.label = render_label(text.substr(body_start, close - body_start));
    out.shape = spec.shape;
    pos = close + spec.close.size();
    return true;
  }
  return true;
}

// An `o`/`x` end marker touches a connector's `-`, `.` or `=`.
bool is_marker_o_or_x(std::string_view text, std::size_t pos) {
  if (pos + 1 >= text.size()) {
    return false;
  }
  auto const c = text[pos];
  if (c != 'o' and c != 'x') {
    return false;
  }
  auto const adjacent = text[pos + 1];
  return adjacent == '-' or adjacent == '.' or adjacent == '=';
}

std::string_view read_connector(std::string_view text, std::size_t &pos) {
  auto const start = pos;
  while (pos < text.size()) {
    if (is_connector_char(text[pos])) {
      ++pos;
      continue;
    }
    // A trailing `o`/`x` marker sits against the connector body just read.
    if ((text[pos] == 'o' or text[pos] == 'x') and pos > start) {
      auto const previous = text[pos - 1];
      if (previous == '-' or previous == '.' or previous == '=') {
        ++pos;
        continue;
      }
    }
    if (is_marker_o_or_x(text, pos)) {
      ++pos;
      continue;
    }
    break;
  }
  return text.substr(start, pos - start);
}

// A connector fragment that mermaid uses before an inline label: `-- text -->`,
// `-. text .->`, `== text ==>`.
bool opens_inline_label(std::string_view connector) {
  if (connector.empty() or connector.front() == '<' or connector.back() == '>') {
    return false;
  }
  for (auto c : connector) {
    if (c != '-' and c != '.' and c != '=') {
      return false;
    }
  }
  return true;
}

} // namespace

std::optional<GraphResult> parse_flowchart(Source const &source) {
  if (source.lines.empty()) {
    return std::nullopt;
  }
  auto const header = trim(source.lines[0]);
  auto const space = header.find_first_of(" \t");
  auto const keyword = lower(space == std::string_view::npos ? header : header.substr(0, space));
  if (keyword != "flowchart" and keyword != "graph") {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  if (space != std::string_view::npos) {
    auto const direction = lower(trim(header.substr(space + 1)));
    if (direction == "lr" or direction == "rl") {
      result.options.flow = graph::FlowDirection::RIGHT;
    }
  }
  result.options.max_node_label_width = 28;
  result.options.max_edge_label_width = 20;
  result.options.layer_spacing = 3;
  result.options.curved_edges = true;

  auto class_defs = std::map<std::string, std::string> { };
  auto node_classes = std::map<std::string, std::string> { };
  auto node_styles = std::map<std::string, std::string> { };
  struct LinkStyle {
    std::vector<std::size_t> edges;
    std::string style;
  };
  auto link_styles = std::vector<LinkStyle> { };
  auto cluster_stack = std::vector<std::size_t> { };

  auto touch_clusters = [&](std::string const &id) {
    auto const index = result.graph.find_node(id);
    if (index == graph::Graph::npos) {
      return;
    }
    for (auto cluster : cluster_stack) {
      auto &nodes = result.graph.get_clusters()[cluster].nodes;
      if (std::find(nodes.begin(), nodes.end(), index) == nodes.end()) {
        nodes.push_back(index);
      }
    }
  };
  auto add_ref = [&](NodeRef const &ref) {
    auto const index = add_node(result.graph, ref.id, ref.label, ref.shape);
    touch_clusters(ref.id);
    return index;
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (line == "end") {
      if (not cluster_stack.empty()) {
        cluster_stack.pop_back();
      }
      continue;
    }
    if (line.starts_with("subgraph")) {
      auto const rest = trim(line.substr(8));
      auto id = std::string { };
      auto title = std::string { };
      if (rest.empty()) {
        id = "subgraph" + std::to_string(result.graph.get_clusters().size());
        title = id;
      } else {
        auto const bracket = rest.find('[');
        if (bracket != std::string_view::npos) {
          id = std::string(trim(rest.substr(0, bracket)));
          auto const close = rest.rfind(']');
          auto const body = close != std::string_view::npos and close > bracket
              ? rest.substr(bracket + 1, close - bracket - 1)
              : rest.substr(bracket + 1);
          title = strip_quotes(body);
        } else {
          id = std::string(rest);
          title = std::string(rest);
        }
      }
      if (id.empty()) {
        id = title;
      }
      if (title.empty()) {
        title = id;
      }
      auto const cluster = result.graph.add_cluster(id, title);
      cluster_stack.push_back(cluster);
      continue;
    }
    if (line.starts_with("classDef ")) {
      auto const rest = trim(line.substr(9));
      auto const space_at = rest.find_first_of(" \t");
      if (space_at != std::string_view::npos) {
        class_defs[std::string(trim(rest.substr(0, space_at)))] = std::string(trim(rest.substr(space_at + 1)));
      }
      continue;
    }
    if (line.starts_with("class ")) {
      auto const rest = trim(line.substr(6));
      auto const space_at = rest.find_first_of(" \t");
      if (space_at != std::string_view::npos) {
        auto const class_name = std::string(trim(rest.substr(space_at + 1)));
        for (auto const &name : split_commas(rest.substr(0, space_at))) {
          node_classes[std::string(trim(name))] = class_name;
        }
      }
      continue;
    }
    if (line.starts_with("style ")) {
      auto const rest = trim(line.substr(6));
      auto const space_at = rest.find_first_of(" \t");
      if (space_at != std::string_view::npos) {
        auto const node = std::string(trim(rest.substr(0, space_at)));
        auto &style = node_styles[node];
        if (not style.empty()) {
          style += ',';
        }
        style += std::string(trim(rest.substr(space_at + 1)));
      }
      continue;
    }
    if (line.starts_with("linkStyle ")) {
      auto const rest = trim(line.substr(10));
      auto const space_at = rest.find_first_of(" \t");
      if (space_at != std::string_view::npos) {
        auto entry = LinkStyle { };
        for (auto const &index_text : split_commas(rest.substr(0, space_at))) {
          auto const number = trim(index_text);
          if (not number.empty() and std::all_of(number.begin(), number.end(), [](char c) {
                return std::isdigit(static_cast<unsigned char>(c)) != 0;
              })) {
            auto value = std::size_t { 0 };
            for (auto c : number) {
              value = value * 10 + std::size_t(c - '0');
            }
            entry.edges.push_back(value);
          }
        }
        entry.style = std::string(trim(rest.substr(space_at + 1)));
        link_styles.push_back(std::move(entry));
      }
      continue;
    }
    if (line.starts_with("click ") or line.starts_with("cssClass ") or line.starts_with("direction ")) {
      continue;
    }

    // A node/edge statement: node groups joined by connectors, each connector
    // optionally carrying an inline or pipe label.
    auto const text = std::string_view(line);
    auto pos = std::size_t { 0 };
    auto read_group = [&]() {
      auto group = std::vector<std::size_t> { };
      while (true) {
        auto ref = NodeRef { };
        if (not read_node(text, pos, ref)) {
          break;
        }
        group.push_back(add_ref(ref));
        auto const before = pos;
        while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
          ++pos;
        }
        if (pos < text.size() and text[pos] == '&') {
          ++pos;
          continue;
        }
        pos = before;
        break;
      }
      return group;
    };
    auto current = read_group();
    while (not current.empty()) {
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      if (pos < text.size() and text[pos] == ';') {
        ++pos;
        continue;
      }
      if (pos >= text.size()) {
        break;
      }
      auto connector = read_connector(text, pos);
      if (connector.empty()) {
        break;
      }
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      auto label = std::string { };
      if (pos < text.size() and text[pos] == '|') {
        auto const close = text.find('|', pos + 1);
        if (close == std::string_view::npos) {
          break;
        }
        label = render_label(text.substr(pos + 1, close - pos - 1));
        pos = close + 1;
      } else if (opens_inline_label(connector) and pos < text.size()) {
        // `-- text -->`: the label sits between the opening fragment and the
        // closing connector. Scan for a connector run of at least two
        // characters, so a `-` inside the label text is not taken as the close.
        auto scan = pos;
        auto found = std::string_view { };
        while (scan < text.size()) {
          if (is_connector_char(text[scan]) or is_marker_o_or_x(text, scan)) {
            auto end = scan;
            auto candidate = read_connector(text, end);
            if (candidate.size() >= 2) {
              found = candidate;
              break;
            }
            scan = end;
            continue;
          }
          ++scan;
        }
        if (not found.empty()) {
          auto const body = trim(text.substr(pos, scan - pos));
          if (not body.empty()) {
            label = render_label(body);
            connector = found;
            pos = scan + found.size();
          }
        }
      }
      auto target = read_group();
      if (target.empty()) {
        break;
      }
      for (auto source_node : current) {
        for (auto target_node : target) {
          (void)add_edge(result.graph, source_node, target_node, connector, label);
        }
      }
      current = std::move(target);
    }
  }

  // Apply class and style declarations once every node exists.
  for (auto const &[id, class_name] : node_classes) {
    auto const found = class_defs.find(class_name);
    if (found != class_defs.end()) {
      apply_color(result.graph, found->second, id);
    }
  }
  for (auto const &[id, style] : node_styles) {
    apply_color(result.graph, style, id);
  }
  for (auto const &entry : link_styles) {
    for (auto const &part : split_commas(entry.style)) {
      auto const colon = part.find(':');
      if (colon == std::string::npos) {
        continue;
      }
      auto const key = lower(trim(std::string_view(part).substr(0, colon)));
      auto const value = trim(std::string_view(part).substr(colon + 1));
      auto const color = key == "stroke" ? parse_color(value) : std::nullopt;
      if (not color) {
        continue;
      }
      for (auto edge_index : entry.edges) {
        if (edge_index < result.graph.get_edges().size()) {
          result.graph.get_edges()[edge_index].color = *color;
        }
      }
    }
  }

  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

}
