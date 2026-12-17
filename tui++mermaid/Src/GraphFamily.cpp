#include "MermaidInternal.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace tui::mermaid::detail {

namespace {

bool has_arrow_prefix(std::string_view line, std::string_view word) {
  auto const trimmed = trim(line);
  return trimmed == word or trimmed.starts_with(std::string(word) + " ") or trimmed.starts_with(std::string(word) + "\t");
}

// Adds `index` to `cluster`'s member list once.
void add_to_cluster(graph::Graph &graph, std::size_t cluster, std::size_t node) {
  if (cluster >= graph.get_clusters().size()) {
    return;
  }
  auto &nodes = graph.get_clusters()[cluster].nodes;
  if (std::find(nodes.begin(), nodes.end(), node) == nodes.end()) {
    nodes.push_back(node);
  }
}

void add_to_stack(graph::Graph &graph, std::vector<std::size_t> const &stack, std::size_t node) {
  for (auto cluster : stack) {
    add_to_cluster(graph, cluster, node);
  }
}

// The style declarations shared by the class, state and block grammars:
// `classDef name style`, `cssClass "id" name`, `style id style`.
struct StyleTable {
  std::map<std::string, std::string> defs;
  std::map<std::string, std::string> classes;
  std::map<std::string, std::string> direct;

  bool consume(std::string_view line) {
    if (line.starts_with("classDef ")) {
      auto const rest = trim(line.substr(9));
      auto const space_at = rest.find_first_of(" \t");
      if (space_at != std::string_view::npos) {
        defs[std::string(trim(rest.substr(0, space_at)))] = std::string(trim(rest.substr(space_at + 1)));
      }
      return true;
    }
    if (line.starts_with("cssClass ")) {
      auto const rest = trim(line.substr(9));
      auto const space_at = rest.find_first_of(" \t");
      if (space_at != std::string_view::npos) {
        auto const class_name = strip_quotes(rest.substr(space_at + 1));
        classes[strip_quotes(rest.substr(0, space_at))] = class_name;
      }
      return true;
    }
    if (line.starts_with("style ")) {
      auto const rest = trim(line.substr(6));
      auto const space_at = rest.find_first_of(" \t");
      if (space_at != std::string_view::npos) {
        auto &style = direct[std::string(trim(rest.substr(0, space_at)))];
        if (not style.empty()) {
          style += ',';
        }
        style += std::string(trim(rest.substr(space_at + 1)));
      }
      return true;
    }
    return false;
  }

  void apply(graph::Graph &graph) const {
    for (auto const &[id, class_name] : classes) {
      if (auto found = defs.find(class_name); found != defs.end()) {
        apply_color(graph, found->second, id);
      }
    }
    for (auto const &[id, style] : direct) {
      apply_color(graph, style, id);
    }
  }
};

// Splits `line` at the first whole-word occurrence of `keyword`; returns the
// parts and whether it was found.
bool split_at_word(std::string_view line, std::string_view keyword, std::string_view &before, std::string_view &after) {
  for (auto at = line.find(keyword); at != std::string_view::npos; at = line.find(keyword, at + 1)) {
    auto const boundary_before = at == 0 or std::isspace(static_cast<unsigned char>(line[at - 1])) != 0;
    auto const end = at + keyword.size();
    auto const boundary_after = end >= line.size() or std::isspace(static_cast<unsigned char>(line[end])) != 0;
    if (boundary_before and boundary_after) {
      before = trim(line.substr(0, at));
      after = trim(line.substr(end));
      return true;
    }
  }
  return false;
}

std::string first_token(std::string_view text) {
  auto const value = trim(text);
  auto const space = value.find_first_of(" \t({");
  return std::string(space == std::string_view::npos ? value : value.substr(0, space));
}

} // namespace

// ---------------------------------------------------------------------------
// classDiagram

std::optional<GraphResult> parse_class(Source const &source) {
  if (source.lines.empty() or not has_arrow_prefix(source.lines[0], "classDiagram") and not has_arrow_prefix(source.lines[0], "classDiagram-v2")) {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.flow = graph::FlowDirection::DOWN;
  result.options.max_node_label_width = 36;
  result.options.max_edge_label_width = 20;
  result.options.node_spacing = 3;
  result.options.layer_spacing = 3;

  auto lines_by_class = std::map<std::string, std::vector<std::string>> { };
  auto annotations = std::map<std::string, std::vector<std::string>> { };
  auto styles = StyleTable { };
  auto cluster_stack = std::vector<std::size_t> { };
  auto block_class = std::string { };

  auto class_label = [&](std::string const &id) {
    auto lines = std::vector<std::string> { id };
    if (auto found = annotations.find(id); found != annotations.end()) {
      for (auto const &annotation : found->second) {
        lines.push_back(annotation);
      }
    }
    if (auto found = lines_by_class.find(id); found != lines_by_class.end()) {
      if (not found->second.empty()) {
        lines.push_back(std::string(24, '-'));
        for (auto const &member : found->second) {
          lines.push_back(member);
        }
      }
    }
    auto text = std::string { };
    for (auto i = std::size_t { 0 }; i < lines.size(); ++i) {
      if (i > 0) {
        text += '\n';
      }
      text += lines[i];
    }
    return text;
  };
  auto ensure_class = [&](std::string const &id) {
    auto const index = add_node(result.graph, id, class_label(id));
    add_to_stack(result.graph, cluster_stack, index);
    return index;
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (not block_class.empty()) {
      if (line == "}") {
        block_class.clear();
        continue;
      }
      if (line.starts_with("<<")) {
        annotations[block_class].push_back("«" + std::string(trim(line.substr(2, line.size() > 4 and line.ends_with(">>") ? line.size() - 4 : 2))) + "»");
      } else {
        lines_by_class[block_class].push_back(std::string(line));
      }
      continue;
    }
    if (line == "}") {
      if (not cluster_stack.empty()) {
        cluster_stack.pop_back();
      }
      continue;
    }
    if (line.starts_with("direction ")) {
      auto const direction = lower(trim(line.substr(10)));
      if (direction == "lr" or direction == "rl") {
        result.options.flow = graph::FlowDirection::RIGHT;
      } else {
        result.options.flow = graph::FlowDirection::DOWN;
      }
      continue;
    }
    if (line.starts_with("classDef ") or line.starts_with("cssClass ") or line.starts_with("style ")) {
      styles.consume(line);
      continue;
    }
    if (line.starts_with("click ") or line.starts_with("note ") or line.starts_with("link ")) {
      continue;
    }
    if (line.starts_with("namespace ")) {
      auto const rest = trim(line.substr(10));
      auto const brace = rest.find('{');
      auto const name = strip_quotes(trim(brace == std::string_view::npos ? rest : rest.substr(0, brace)));
      auto const cluster = result.graph.add_cluster("namespace:" + name, name);
      cluster_stack.push_back(cluster);
      continue;
    }
    if (line.starts_with("class ")) {
      auto const rest = trim(line.substr(6));
      auto const brace = rest.find('{');
      auto const head = trim(brace == std::string_view::npos ? rest : rest.substr(0, brace));
      auto const id = first_token(head);
      if (id.empty()) {
        continue;
      }
      ensure_class(id);
      if (brace != std::string_view::npos) {
        block_class = id;
      }
      continue;
    }
    if (line.starts_with("<<")) {
      auto const rest = trim(line.substr(2));
      auto const close = rest.find(">>");
      if (close == std::string_view::npos) {
        continue;
      }
      auto const annotation = std::string(trim(rest.substr(0, close)));
      auto const target = first_token(rest.substr(close + 2));
      if (not target.empty()) {
        annotations[target].push_back("«" + annotation + "»");
        ensure_class(target);
      }
      continue;
    }

    // A relationship: `Left card? <connector> card? Right : label`.
    struct ConnectorSpec {
      std::string_view token;
      bool forward = true;        // left to right
      GraphEdgeHead head = GraphEdgeHead::NONE;
      GraphEdgeHead tail = GraphEdgeHead::NONE;
      GraphEdgeLine line = GraphEdgeLine::SOLID;
    };
    static constexpr ConnectorSpec connectors[] = {
        { "<|--", false, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::SOLID },
        { "--|>", true, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::SOLID },
        { "<|..", false, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::DOTTED },
        { "..|>", true, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::DOTTED },
        { "*--", true, GraphEdgeHead::NONE, GraphEdgeHead::CROSS, GraphEdgeLine::SOLID },
        { "--*", true, GraphEdgeHead::CROSS, GraphEdgeHead::NONE, GraphEdgeLine::SOLID },
        { "o--", true, GraphEdgeHead::NONE, GraphEdgeHead::CIRCLE, GraphEdgeLine::SOLID },
        { "--o", true, GraphEdgeHead::CIRCLE, GraphEdgeHead::NONE, GraphEdgeLine::SOLID },
        { "-->", true, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::SOLID },
        { "<--", false, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::SOLID },
        { "..>", true, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::DOTTED },
        { "<..", false, GraphEdgeHead::ARROW, GraphEdgeHead::NONE, GraphEdgeLine::DOTTED },
        { "--", true, GraphEdgeHead::NONE, GraphEdgeHead::NONE, GraphEdgeLine::SOLID },
        { "..", true, GraphEdgeHead::NONE, GraphEdgeHead::NONE, GraphEdgeLine::DOTTED },
    };
    auto matched = false;
    for (auto const &spec : connectors) {
      auto const at = line.find(spec.token);
      if (at == std::string_view::npos) {
        continue;
      }
      auto const left_text = trim(line.substr(0, at));
      auto const right_all = trim(line.substr(at + spec.token.size()));
      auto const colon = right_all.rfind(':');
      auto const right_text = colon == std::string_view::npos ? right_all : trim(right_all.substr(0, colon));
      auto const label = colon == std::string_view::npos ? std::string { } : render_label(trim(right_all.substr(colon + 1)));
      // Strip cardinality strings from the ends.
      auto take_side = [](std::string_view text) {
        auto name = std::string { };
        auto quote_a = text.find('"');
        if (quote_a != std::string_view::npos) {
          auto quote_b = text.find('"', quote_a + 1);
          if (quote_b != std::string_view::npos) {
            text = std::string(trim(text.substr(0, quote_a))) + std::string(trim(text.substr(quote_b + 1)));
          }
        }
        auto const brace = text.find_first_of("({");
        name = std::string(trim(brace == std::string_view::npos ? text : text.substr(0, brace)));
        if (not name.empty() and name.find('~') != std::string::npos) {
          // Keep generics in the node id so `List~T~` stays one class.
          auto const tilde = text.find('~');
          auto const close = text.find('~', tilde + 1);
          if (close != std::string_view::npos) {
            name = std::string(trim(text.substr(0, close + 1)));
          }
        }
        return name;
      };
      auto left = take_side(left_text);
      auto right = take_side(right_text);
      if (left.empty() or right.empty()) {
        continue;
      }
      auto const left_index = ensure_class(left);
      auto const right_index = ensure_class(right);
      auto const from = spec.forward ? left_index : right_index;
      auto const to = spec.forward ? right_index : left_index;
      auto const edge = result.graph.add_edge(from, to, label);
      if (edge != graph::Graph::npos) {
        auto &model = result.graph.get_edges()[edge];
        model.head = spec.head;
        model.tail = spec.tail;
        model.line = spec.line;
      }
      matched = true;
      break;
    }
    if (not matched) {
      // A bare class declaration seen only through a note or a member line.
      auto const id = first_token(line);
      if (not id.empty() and id.find_first_of(" \t") == std::string::npos) {
        ensure_class(id);
      }
    }
  }
  // Refresh labels now that members are complete.
  for (auto &node : result.graph.get_nodes()) {
    node.label = class_label(node.id);
  }
  styles.apply(result.graph);
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

// ---------------------------------------------------------------------------
// stateDiagram

std::optional<GraphResult> parse_state(Source const &source) {
  if (source.lines.empty() or
      (not has_arrow_prefix(source.lines[0], "stateDiagram") and not has_arrow_prefix(source.lines[0], "stateDiagram-v2"))) {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.max_node_label_width = 28;
  result.options.max_edge_label_width = 20;
  result.options.layer_spacing = 3;
  auto styles = StyleTable { };
  auto cluster_stack = std::vector<std::size_t> { };
  auto descriptions = std::map<std::string, std::string> { };
  auto pending_states = std::vector<std::pair<std::string, std::string>> { };
  auto composite_stack = std::vector<std::string> { };

  auto state_id = [](std::string_view token) {
    auto const value = trim(token);
    if (value == "[*]") {
      return std::string("__state_dot");
    }
    return std::string(value);
  };
  auto add_state = [&](std::string const &id, std::string const &label, std::optional<graph::NodeShape> shape) {
    auto const index = add_node(result.graph, id, label.empty() ? (id == "__state_dot" ? std::string("●") : id) : label, shape);
    add_to_stack(result.graph, cluster_stack, index);
    return index;
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty() or line == "--") {
      continue;
    }
    if (line == "}") {
      if (not cluster_stack.empty()) {
        cluster_stack.pop_back();
      }
      if (not composite_stack.empty()) {
        composite_stack.pop_back();
      }
      continue;
    }
    if (line.starts_with("direction ")) {
      auto const direction = lower(trim(line.substr(10)));
      result.options.flow = (direction == "lr" or direction == "rl") ? graph::FlowDirection::RIGHT : graph::FlowDirection::DOWN;
      continue;
    }
    if (line.starts_with("classDef ") or line.starts_with("cssClass ") or line.starts_with("style ")) {
      styles.consume(line);
      continue;
    }
    if (line.starts_with("note ") or line.starts_with("click ")) {
      continue;
    }
    if (line.starts_with("state ")) {
      auto const rest = trim(line.substr(6));
      auto const brace = rest.find('{');
      if (brace != std::string_view::npos) {
        auto head = trim(rest.substr(0, brace));
        auto const as = head.rfind(" as ");
        if (as != std::string_view::npos) {
          descriptions[std::string(trim(head.substr(as + 4)))] = strip_quotes(head.substr(0, as));
          head = trim(head.substr(as + 4));
        }
        auto const name = std::string(trim(head));
        if (name.empty()) {
          continue;
        }
        auto const cluster = result.graph.add_cluster("state:" + name, descriptions.count(name) ? descriptions[name] : name);
        cluster_stack.push_back(cluster);
        composite_stack.push_back(name);
        add_state(name, descriptions.count(name) ? descriptions[name] : name, graph::NodeShape::ROUNDED);
        continue;
      }
      auto const as = rest.rfind(" as ");
      auto shape = std::optional<graph::NodeShape> { };
      if (rest.find("<<choice>>") != std::string_view::npos) {
        shape = graph::NodeShape::DIAMOND;
      } else if (rest.find("<<fork>>") != std::string_view::npos or rest.find("<<join>>") != std::string_view::npos) {
        shape = graph::NodeShape::STADIUM;
      }
      auto id = std::string { };
      auto label = std::string { };
      if (as != std::string_view::npos) {
        label = strip_quotes(rest.substr(0, as));
        auto after = trim(rest.substr(as + 4));
        auto const annotation = after.find("<<");
        id = std::string(trim(annotation == std::string_view::npos ? after : after.substr(0, annotation)));
        descriptions[id] = label;
      } else {
        auto const annotation = rest.find("<<");
        id = std::string(trim(annotation == std::string_view::npos ? rest : rest.substr(0, annotation)));
      }
      if (id.empty()) {
        continue;
      }
      pending_states.emplace_back(id, label);
      continue;
    }

    // `State : description`
    if (auto const colon = line.find(':'); colon != std::string_view::npos and line.find("-->") == std::string_view::npos) {
      auto const left = trim(line.substr(0, colon));
      auto const label = render_label(line.substr(colon + 1));
      if (not left.empty()) {
        descriptions[std::string(left)] = label;
        add_state(std::string(left), label, std::nullopt);
      }
      continue;
    }
    // A transition: `From --> To : label`
    auto const arrow = line.find("-->");
    if (arrow != std::string_view::npos) {
      auto const left = trim(line.substr(0, arrow));
      auto const rest = trim(line.substr(arrow + 3));
      auto const colon = rest.find(':');
      auto const right = colon == std::string_view::npos ? rest : trim(rest.substr(0, colon));
      auto const label = colon == std::string_view::npos ? std::string { } : render_label(trim(rest.substr(colon + 1)));
      if (left.empty() or right.empty()) {
        continue;
      }
      auto const from = add_state(state_id(left), left == "[*]" ? std::string("●") : descriptions.count(std::string(left)) ? descriptions[std::string(left)] : std::string(left), std::nullopt);
      auto const to = add_state(state_id(right), right == "[*]" ? std::string("◉") : descriptions.count(std::string(right)) ? descriptions[std::string(right)] : std::string(right), std::nullopt);
      auto const edge = result.graph.add_edge(from, to, label);
      if (edge != graph::Graph::npos) {
        result.graph.get_edges()[edge].head = GraphEdgeHead::ARROW;
      }
      continue;
    }
  }
  for (auto const &[id, label] : pending_states) {
    add_state(id, label, std::nullopt);
  }
  for (auto const &[id, label] : descriptions) {
    if (auto found = result.graph.find_node(id); found != graph::Graph::npos) {
      result.graph.get_nodes()[found].label = label;
    }
  }
  styles.apply(result.graph);
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

// ---------------------------------------------------------------------------
// erDiagram

std::optional<GraphResult> parse_er(Source const &source) {
  if (source.lines.empty() or not has_arrow_prefix(source.lines[0], "erDiagram")) {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.max_node_label_width = 32;
  result.options.max_edge_label_width = 20;
  result.options.node_spacing = 3;
  result.options.layer_spacing = 3;
  auto attributes = std::map<std::string, std::vector<std::string>> { };
  auto open_entity = std::string { };

  auto entity_label = [&](std::string const &id) {
    auto text = id;
    if (auto found = attributes.find(id); found != attributes.end() and not found->second.empty()) {
      text += '\n' + std::string(16, '-');
      for (auto const &line : found->second) {
        text += '\n' + line;
      }
    }
    return text;
  };
  auto ensure_entity = [&](std::string const &id) {
    add_node(result.graph, id, entity_label(id));
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (not open_entity.empty()) {
      if (line == "}") {
        open_entity.clear();
        continue;
      }
      auto const space = line.find_first_of(" \t");
      if (space != std::string_view::npos) {
        auto const type = trim(line.substr(0, space));
        auto const rest = trim(line.substr(space + 1));
        auto const name_end = rest.find_first_of(" \t");
        auto const name = trim(rest.substr(0, name_end));
        auto const keys = name_end == std::string_view::npos ? std::string_view { } : trim(rest.substr(name_end));
        auto const comment_at = keys.find('"');
        auto const key_text = trim(comment_at == std::string_view::npos ? keys : keys.substr(0, comment_at));
        auto entry = std::string(name) + " : " + std::string(type);
        if (not key_text.empty()) {
          entry += ' ';
          entry += key_text;
        }
        attributes[open_entity].push_back(std::move(entry));
      }
      continue;
    }
    if (line == "}") {
      continue;
    }
    if (line.starts_with("classDef ") or line.starts_with("cssClass ") or line.starts_with("style ") or line.starts_with("click ")) {
      continue;
    }
    if (line.ends_with("{")) {
      auto const name = std::string(trim(line.substr(0, line.size() - 1)));
      if (not name.empty()) {
        open_entity = name;
        ensure_entity(name);
      }
      continue;
    }
    // A relationship: `Left card--card Right : label`.
    auto const colon = line.find(':');
    auto const relation = colon == std::string_view::npos ? std::string_view(line) : trim(line.substr(0, colon));
    auto const label = colon == std::string_view::npos ? std::string { } : render_label(line.substr(colon + 1));
    auto const dash = relation.find("--");
    auto const dots = relation.find("..");
    auto const bar = dash != std::string_view::npos ? dash : dots;
    if (bar == std::string_view::npos) {
      // A bare entity name.
      auto const name = first_token(relation);
      if (not name.empty()) {
        ensure_entity(name);
      }
      continue;
    }
    auto const dashed = dash == std::string_view::npos;
    // The connector spans the run of cardinality characters around `bar`.
    auto is_card = [](char c) {
      return c == '|' or c == 'o' or c == '{' or c == '}' or c == '-' or c == '.';
    };
    auto start = bar;
    while (start > 0 and is_card(relation[start - 1])) {
      --start;
    }
    auto end = bar + 2;
    while (end < relation.size() and is_card(relation[end])) {
      ++end;
    }
    auto const connector = relation.substr(start, end - start);
    auto const left = trim(relation.substr(0, start));
    auto const right = trim(relation.substr(end));
    if (left.empty() or right.empty()) {
      continue;
    }
    auto const left_id = std::string(left);
    auto const right_id = std::string(right);
    auto const left_index = add_node(result.graph, left_id, entity_label(left_id));
    auto const right_index = add_node(result.graph, right_id, entity_label(right_id));
    auto const edge = result.graph.add_edge(left_index, right_index, label);
    if (edge != graph::Graph::npos) {
      auto &model = result.graph.get_edges()[edge];
      auto const middle = connector.find(dashed ? ".." : "--");
      auto const left_card = middle == std::string_view::npos ? std::string_view { } : connector.substr(0, middle);
      auto const right_card = middle == std::string_view::npos ? std::string_view { } : connector.substr(middle + 2);
      model.head = (right_card.find('{') != std::string_view::npos or right_card.find('o') != std::string_view::npos) ? GraphEdgeHead::CIRCLE : GraphEdgeHead::NONE;
      model.tail = (left_card.find('}') != std::string_view::npos or left_card.find('o') != std::string_view::npos) ? GraphEdgeHead::CIRCLE : GraphEdgeHead::NONE;
      model.line = dashed ? GraphEdgeLine::DOTTED : GraphEdgeLine::SOLID;
    }
  }
  for (auto &node : result.graph.get_nodes()) {
    node.label = entity_label(node.id);
  }
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

// ---------------------------------------------------------------------------
// requirementDiagram

std::optional<GraphResult> parse_requirement(Source const &source) {
  if (source.lines.empty() or not has_arrow_prefix(source.lines[0], "requirementDiagram")) {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.max_node_label_width = 32;
  result.options.max_edge_label_width = 20;
  auto open_name = std::string { };
  auto fields = std::map<std::string, std::vector<std::string>> { };

  auto build_label = [&](std::string const &id) {
    auto text = id;
    if (auto found = fields.find(id); found != fields.end()) {
      for (auto const &field : found->second) {
        text += '\n' + field;
      }
    }
    return text;
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (not open_name.empty()) {
      if (line == "}") {
        open_name.clear();
        continue;
      }
      if (auto const colon = line.find(':'); colon != std::string_view::npos) {
        auto const key = std::string(trim(line.substr(0, colon)));
        auto const value = render_label(line.substr(colon + 1));
        fields[open_name].push_back(key + ": " + value);
      }
      continue;
    }
    if (line == "}") {
      continue;
    }
    if (line.ends_with("{")) {
      auto const head = trim(line.substr(0, line.size() - 1));
      auto const space = head.find_first_of(" \t");
      auto const name = std::string(space == std::string_view::npos ? head : trim(head.substr(space + 1)));
      if (not name.empty() and name.find('-') == std::string::npos) {
        open_name = name;
        add_node(result.graph, name, build_label(name));
        continue;
      }
    }
    // `a - satisfies -> b` or `a <- copies - b`
    auto const arrow_right = line.find("->");
    auto const arrow_left = line.find("<-");
    auto const arrow = arrow_right != std::string_view::npos ? arrow_right : arrow_left;
    if (arrow == std::string_view::npos) {
      if (line.starts_with("classDef ") or line.starts_with("style ") or line.starts_with("click ")) {
        continue;
      }
      continue;
    }
    auto const left_part = trim(line.substr(0, arrow));
    auto const right_part = trim(line.substr(arrow + 2));
    auto const dash = left_part.find('-');
    if (dash == std::string_view::npos) {
      continue;
    }
    auto const left = trim(left_part.substr(0, dash));
    auto const label = std::string(trim(left_part.substr(dash + 1)));
    auto const right = first_token(right_part);
    if (left.empty() or right.empty()) {
      continue;
    }
    auto const left_index = add_node(result.graph, std::string(left), build_label(std::string(left)));
    auto const right_index = add_node(result.graph, right, build_label(right));
    auto const forward = arrow_right != std::string_view::npos;
    auto const from = forward ? left_index : right_index;
    auto const to = forward ? right_index : left_index;
    auto const edge = result.graph.add_edge(from, to, label);
    if (edge != graph::Graph::npos) {
      result.graph.get_edges()[edge].head = GraphEdgeHead::ARROW;
    }
  }
  for (auto &node : result.graph.get_nodes()) {
    node.label = build_label(node.id);
  }
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

// ---------------------------------------------------------------------------
// C4

std::optional<GraphResult> parse_c4(Source const &source) {
  if (source.lines.empty()) {
    return std::nullopt;
  }
  auto const keyword = first_token(source.lines[0]);
  if (not keyword.starts_with("C4")) {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.max_node_label_width = 32;
  result.options.max_edge_label_width = 24;
  result.options.node_spacing = 3;
  result.options.layer_spacing = 3;
  auto cluster_stack = std::vector<std::size_t> { };

  // Splits `kind(args)` into kind and top-level argument strings.
  auto parse_call = [](std::string_view line, std::string &kind, std::vector<std::string> &args) {
    auto const open = line.find('(');
    if (open == std::string_view::npos or not line.ends_with(")")) {
      return false;
    }
    kind = lower(trim(line.substr(0, open)));
    auto const body = trim(line.substr(open + 1, line.size() - open - 2));
    args.clear();
    for (auto const &part : split_commas(body)) {
      args.push_back(strip_quotes(part));
    }
    return true;
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (line == "}") {
      if (not cluster_stack.empty()) {
        cluster_stack.pop_back();
      }
      continue;
    }
    if (line.starts_with("UpdateElementStyle") or line.starts_with("UpdateRelStyle") or line.starts_with("UpdateLayoutConfig") or
        line.starts_with("LAYOUT_") or line.starts_with("LAY_")) {
      continue;
    }
    auto body = line;
    auto opens_block = false;
    if (body.ends_with("{")) {
      opens_block = true;
      body = trim(body.substr(0, body.size() - 1));
    }
    auto kind = std::string { };
    auto args = std::vector<std::string> { };
    if (not parse_call(body, kind, args)) {
      continue;
    }
    if (kind == "rel" or kind == "birel" or kind == "rel_back" or kind == "rel_u" or kind == "rel_d" or
        kind == "rel_l" or kind == "rel_r" or kind == "rel_neighbor" or kind == "rel_index") {
      if (args.size() < 2) {
        continue;
      }
      auto const from = result.graph.find_node(args[0]);
      auto const to = result.graph.find_node(args[1]);
      if (from == graph::Graph::npos or to == graph::Graph::npos) {
        continue;
      }
      auto label = args.size() > 2 ? args[2] : std::string { };
      auto const reverse = kind == "rel_back" or kind == "rel_l";
      // `Rel_Back` and side relations still connect the two elements; the side
      // is a layout hint the layered layout does not take.
      auto const edge = result.graph.add_edge(reverse ? to : from, reverse ? from : to, label);
      if (edge != graph::Graph::npos) {
        result.graph.get_edges()[edge].head = kind == "birel" ? GraphEdgeHead::ARROW : GraphEdgeHead::ARROW;
        result.graph.get_edges()[edge].tail = kind == "birel" ? GraphEdgeHead::ARROW : GraphEdgeHead::NONE;
      }
      continue;
    }
    // An element: `Kind(alias, "label", "descr", tech)`.
    if (args.empty()) {
      continue;
    }
    auto const alias = args[0];
    auto label = args.size() > 1 ? args[1] : alias;
    if (args.size() > 2 and not args[2].empty()) {
      label += '\n' + args[2];
    }
    auto const boundary = kind.find("boundary") != std::string::npos or kind == "deployment_node" or kind == "node" or
                          kind == "node_l" or kind == "node_r";
    if (boundary) {
      auto const cluster = result.graph.add_cluster(alias, args.size() > 1 ? args[1] : alias);
      cluster_stack.push_back(cluster);
      if (not opens_block) {
        cluster_stack.pop_back();
      }
      continue;
    }
    auto const index = add_node(result.graph, alias, label);
    add_to_stack(result.graph, cluster_stack, index);
  }
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

// ---------------------------------------------------------------------------
// gitGraph

std::optional<GraphResult> parse_git(Source const &source) {
  if (source.lines.empty() or first_token(source.lines[0]) != "gitGraph") {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.flow = graph::FlowDirection::RIGHT;
  result.options.max_node_label_width = 28;
  result.options.max_edge_label_width = 12;
  result.options.node_spacing = 2;
  result.options.layer_spacing = 4;

  auto branch_heads = std::map<std::string, std::size_t> { };
  auto commits_by_id = std::map<std::string, std::size_t> { };
  auto current = std::string("main");
  branch_heads[current] = graph::Graph::npos;
  auto counter = 0;
  auto make_commit = [&](std::string const &label, std::optional<graph::NodeShape> shape) {
    auto const id = "commit" + std::to_string(counter++);
    auto const index = add_node(result.graph, id, label, shape);
    return index;
  };
  auto parse_attrs = [](std::string_view text) {
    auto attrs = std::map<std::string, std::string> { };
    // Attribute list `id:"x" tag:"y" type:HIGHLIGHT`.
    auto pos = std::size_t { 0 };
    while (pos < text.size()) {
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      auto const key_start = pos;
      while (pos < text.size() and (std::isalnum(static_cast<unsigned char>(text[pos])) != 0 or text[pos] == '_')) {
        ++pos;
      }
      if (pos == key_start or pos >= text.size() or text[pos] != ':') {
        while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) == 0) {
          ++pos;
        }
        ++pos;
        continue;
      }
      auto const key = lower(text.substr(key_start, pos - key_start));
      ++pos;
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      auto const value_start = pos;
      if (pos < text.size() and text[pos] == '"') {
        ++pos;
        while (pos < text.size() and text[pos] != '"') {
          ++pos;
        }
        attrs[key] = std::string(trim(text.substr(value_start, pos - value_start + (pos < text.size() ? 1 : 0))));
        attrs[key] = strip_quotes(attrs[key]);
        if (pos < text.size()) {
          ++pos;
        }
      } else {
        while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) == 0) {
          ++pos;
        }
        attrs[key] = std::string(trim(text.substr(value_start, pos - value_start)));
      }
    }
    return attrs;
  };
  auto commit_label = [](std::map<std::string, std::string> const &attrs, std::string const &fallback) {
    auto lines = std::vector<std::string> { };
    auto const id = attrs.count("id") ? attrs.at("id") : fallback;
    lines.push_back(id);
    if (attrs.count("tag")) {
      lines.push_back("tag " + attrs.at("tag"));
    }
    if (attrs.count("msg")) {
      lines.push_back(attrs.at("msg"));
    }
    auto text = std::string { };
    for (auto i = std::size_t { 0 }; i < lines.size(); ++i) {
      if (i > 0) {
        text += '\n';
      }
      text += lines[i];
    }
    return text;
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty() or line.starts_with("%%")) {
      continue;
    }
    auto const space = line.find_first_of(" \t");
    auto const keyword = space == std::string_view::npos ? line : line.substr(0, space);
    auto const rest = space == std::string_view::npos ? std::string_view { } : trim(line.substr(space + 1));
    if (keyword == "commit") {
      auto const attrs = parse_attrs(rest);
      auto const type = attrs.count("type") ? lower(attrs.at("type")) : std::string { };
      auto const label = commit_label(attrs, "commit");
      auto const index = make_commit(label, type == "highlight" ? std::optional<graph::NodeShape> { graph::NodeShape::ROUNDED } : std::nullopt);
      if (auto head = branch_heads[current]; head != graph::Graph::npos) {
        auto const edge = result.graph.add_edge(head, index);
        if (edge != graph::Graph::npos) {
          result.graph.get_edges()[edge].head = GraphEdgeHead::ARROW;
        }
      }
      branch_heads[current] = index;
      if (attrs.count("id")) {
        commits_by_id[attrs.at("id")] = index;
      }
    } else if (keyword == "branch") {
      auto const name = first_token(rest);
      if (not name.empty()) {
        auto const parent_branch = current;
        current = name;
        branch_heads[current] = branch_heads.count(parent_branch) ? branch_heads[parent_branch] : graph::Graph::npos;
      }
    } else if (keyword == "checkout" or keyword == "switch") {
      auto const name = first_token(rest);
      if (not name.empty()) {
        current = name;
        branch_heads.try_emplace(current, branch_heads.count("main") ? branch_heads["main"] : graph::Graph::npos);
      }
    } else if (keyword == "merge") {
      auto const name = first_token(rest);
      auto const attrs = parse_attrs(rest.size() > name.size() ? trim(rest.substr(name.size())) : std::string_view { });
      auto const merge_index = make_commit(commit_label(attrs, "merge " + name), std::nullopt);
      auto const from_here = branch_heads[current];
      auto const from_branch = branch_heads.count(name) ? branch_heads[name] : graph::Graph::npos;
      for (auto head : { from_here, from_branch }) {
        if (head != graph::Graph::npos and head != merge_index) {
          auto const edge = result.graph.add_edge(head, merge_index);
          if (edge != graph::Graph::npos) {
            result.graph.get_edges()[edge].head = GraphEdgeHead::ARROW;
          }
        }
      }
      branch_heads[current] = merge_index;
    } else if (keyword == "cherry-pick") {
      auto const attrs = parse_attrs(rest);
      auto const picked = attrs.count("id") and commits_by_id.count(attrs.at("id")) ? commits_by_id[attrs.at("id")] : graph::Graph::npos;
      auto const label = "pick " + (attrs.count("id") ? attrs.at("id") : std::string("?"));
      auto const index = make_commit(label, std::nullopt);
      for (auto head : { branch_heads[current], picked }) {
        if (head != graph::Graph::npos) {
          auto const edge = result.graph.add_edge(head, index);
          if (edge != graph::Graph::npos) {
            result.graph.get_edges()[edge].head = GraphEdgeHead::ARROW;
          }
        }
      }
      branch_heads[current] = index;
    } else if (keyword == "mainBranch") {
      auto const name = first_token(rest);
      if (not name.empty() and name != current and branch_heads.count(current) and branch_heads[current] == graph::Graph::npos) {
        branch_heads[name] = branch_heads[current];
        branch_heads.erase(current);
        current = name;
      }
    }
  }
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

// ---------------------------------------------------------------------------
// block-beta

std::optional<GraphResult> parse_block_diagram(Source const &source) {
  if (source.lines.empty()) {
    return std::nullopt;
  }
  auto const header = trim(source.lines[0]);
  if (not header.starts_with("block-beta") and not header.starts_with("block")) {
    return std::nullopt;
  }
  if (header.starts_with("block-") and not header.starts_with("block-beta")) {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.max_node_label_width = 24;
  result.options.max_edge_label_width = 16;
  auto cluster_stack = std::vector<std::size_t> { };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty() or line.starts_with("columns") or line == "space" or line.starts_with("space:") or line.starts_with("style ")) {
      continue;
    }
    if (line == "end") {
      if (not cluster_stack.empty()) {
        cluster_stack.pop_back();
      }
      continue;
    }
    if (line.starts_with("block:")) {
      // `block:id["title"] ... end` opens a nested group.
      auto const rest = trim(line.substr(6));
      auto const bracket = rest.find('[');
      auto const id = std::string(trim(bracket == std::string_view::npos ? rest : rest.substr(0, bracket)));
      auto title = id;
      if (bracket != std::string_view::npos) {
        auto const close = rest.rfind(']');
        title = close != std::string_view::npos ? strip_quotes(rest.substr(bracket + 1, close - bracket - 1)) : id;
      }
      if (id.empty()) {
        continue;
      }
      auto const cluster = result.graph.add_cluster("block:" + id, title);
      cluster_stack.push_back(cluster);
      continue;
    }
    // A statement: node or edge chain; nodes use `id["label"]`/`id` and edges
    // share the flowchart connectors.
    auto const text = std::string_view(line);
    auto pos = std::size_t { 0 };
    auto read_node = [&]() -> std::string {
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      auto const start = pos;
      while (pos < text.size() and (std::isalnum(static_cast<unsigned char>(text[pos])) != 0 or text[pos] == '_' or text[pos] == '-')) {
        ++pos;
      }
      auto const id = std::string(text.substr(start, pos - start));
      if (id.empty()) {
        return id;
      }
      auto label = id;
      auto shape = std::optional<graph::NodeShape> { };
      if (pos < text.size() and text[pos] == '[') {
        auto const close = text.find(']', pos + 1);
        if (close != std::string_view::npos) {
          label = render_label(text.substr(pos + 1, close - pos - 1));
          pos = close + 1;
        }
      }
      if (pos < text.size() and text[pos] == '(') {
        auto const close = text.find(')', pos + 1);
        if (close != std::string_view::npos) {
          pos = close + 1;
        }
      }
      auto const index = add_node(result.graph, id, label, shape);
      add_to_stack(result.graph, cluster_stack, index);
      return id;
    };
    auto const first = read_node();
    if (first.empty()) {
      continue;
    }
    auto current = std::vector<std::string> { first };
    while (pos < text.size()) {
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      auto const connector_start = pos;
      while (pos < text.size() and (text[pos] == '-' or text[pos] == '.' or text[pos] == '=' or text[pos] == '>' or text[pos] == '<' or text[pos] == 'o' or text[pos] == 'x')) {
        if ((text[pos] == 'o' or text[pos] == 'x') and pos > connector_start and
            not (text[pos - 1] == '-' or text[pos - 1] == '.' or text[pos - 1] == '=') and
            not (pos + 1 < text.size() and (text[pos + 1] == '-' or text[pos + 1] == '.' or text[pos + 1] == '='))) {
          break;
        }
        ++pos;
      }
      auto connector = std::string_view(text.substr(connector_start, pos - connector_start));
      if (connector.empty()) {
        break;
      }
      // An inline label between connector fragments: `-- "label" -->`.
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      auto label = std::string { };
      if (pos < text.size() and text[pos] == '"') {
        auto const close = text.find('"', pos + 1);
        if (close != std::string_view::npos) {
          label = render_label(text.substr(pos + 1, close - pos - 1));
          pos = close + 1;
          while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
            ++pos;
          }
          auto const next_start = pos;
          while (pos < text.size() and (text[pos] == '-' or text[pos] == '.' or text[pos] == '=' or text[pos] == '>' or text[pos] == '<')) {
            ++pos;
          }
          if (pos > next_start) {
            connector = text.substr(next_start, pos - next_start);
          }
        }
      }
      auto const target = read_node();
      if (target.empty()) {
        break;
      }
      for (auto const &source_id : current) {
        auto from = result.graph.find_node(source_id);
        auto to = result.graph.find_node(target);
        if (from == graph::Graph::npos or to == graph::Graph::npos) {
          continue;
        }
        (void)add_edge(result.graph, from, to, connector, label);
      }
      current = { target };
    }
  }
  if (not result.graph.get_clusters().empty()) {
    for (auto &cluster : result.graph.get_clusters()) {
      std::sort(cluster.nodes.begin(), cluster.nodes.end());
      cluster.nodes.erase(std::unique(cluster.nodes.begin(), cluster.nodes.end()), cluster.nodes.end());
    }
  }
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

// ---------------------------------------------------------------------------
// architecture-beta

std::optional<GraphResult> parse_architecture(Source const &source) {
  if (source.lines.empty()) {
    return std::nullopt;
  }
  auto const header = trim(source.lines[0]);
  if (not header.starts_with("architecture")) {
    return std::nullopt;
  }
  auto result = GraphResult { };
  result.graph = graph::Graph { true };
  result.options.max_node_label_width = 24;
  result.options.max_edge_label_width = 16;

  auto read_title = [](std::string_view text) {
    auto const bracket = text.find('[');
    auto const close = text.rfind(']');
    if (bracket != std::string_view::npos and close != std::string_view::npos and close > bracket) {
      return strip_quotes(text.substr(bracket + 1, close - bracket - 1));
    }
    return std::string { };
  };
  auto read_word = [](std::string_view text, std::size_t &pos) {
    while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
      ++pos;
    }
    auto const start = pos;
    while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) == 0 and
           text[pos] != '[' and text[pos] != '(' and text[pos] != '{' and text[pos] != ':' and text[pos] != '-') {
      ++pos;
    }
    return std::string(text.substr(start, pos - start));
  };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (line.starts_with("group ")) {
      auto pos = std::size_t { 0 };
      auto const rest = std::string_view(line.substr(6));
      auto const id = read_word(rest, pos);
      if (not id.empty()) {
        auto const title = read_title(rest);
        result.graph.add_cluster(id, title.empty() ? id : title);
      }
      continue;
    }
    if (line.starts_with("service ") or line.starts_with("junction ")) {
      auto const is_junction = line.starts_with("junction ");
      auto pos = std::size_t { 0 };
      auto const rest = std::string_view(line.substr(is_junction ? 9 : 8));
      auto const id = read_word(rest, pos);
      if (id.empty()) {
        continue;
      }
      auto const title = read_title(rest);
      auto const index = add_node(result.graph, id, is_junction ? std::string("•") : title.empty() ? id : title,
                                  is_junction ? std::optional<graph::NodeShape> { graph::NodeShape::CIRCLE } : std::nullopt);
      // `in <group>` places the element inside a group.
      auto const in_at = line.rfind(" in ");
      if (in_at != std::string_view::npos) {
        auto const group = trim(std::string_view(line).substr(in_at + 4));
        if (auto cluster = result.graph.find_cluster(group); cluster != graph::Graph::npos) {
          add_to_cluster(result.graph, cluster, index);
        }
      }
      continue;
    }
    // An edge: `a:R -- B:l` or `a:R --> B:l`.
    auto pos = std::size_t { 0 };
    auto const text = std::string_view(line);
    auto read_side = [&]() {
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
      }
      auto const start = pos;
      while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) == 0 and
             text[pos] != '-' and text[pos] != '<' and text[pos] != '>') {
        ++pos;
      }
      auto token = std::string(text.substr(start, pos - start));
      // A side token is `id:side` or `side:id` with a single-letter side.
      if (auto const colon = token.find(':'); colon != std::string::npos) {
        auto is_side = [](std::string_view value) {
          return value.size() == 1 and (value[0] == 'L' or value[0] == 'R' or value[0] == 'T' or value[0] == 'B');
        };
        auto const left = std::string_view(token).substr(0, colon);
        auto const right = std::string_view(token).substr(colon + 1);
        token = std::string(is_side(left) ? right : left);
      }
      return token;
    };
    auto const first = read_side();
    if (first.empty()) {
      continue;
    }
    while (pos < text.size() and std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
      ++pos;
    }
    auto const connector_start = pos;
    while (pos < text.size() and (text[pos] == '-' or text[pos] == '.' or text[pos] == '<' or text[pos] == '>')) {
      ++pos;
    }
    auto const connector = text.substr(connector_start, pos - connector_start);
    if (connector.empty()) {
      continue;
    }
    auto const second = read_side();
    if (second.empty()) {
      continue;
    }
    auto const from = result.graph.find_node(first);
    auto const to = result.graph.find_node(second);
    if (from == graph::Graph::npos or to == graph::Graph::npos) {
      continue;
    }
    (void)add_edge(result.graph, from, to, connector);
  }
  result.ok = not result.graph.get_nodes().empty();
  if (not result.ok) {
    return std::nullopt;
  }
  return result;
}

}
