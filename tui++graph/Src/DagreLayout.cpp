#include "DagreLayout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace tui::graph::detail {

namespace {

constexpr std::size_t NO_NODE = static_cast<std::size_t>(-1);
constexpr int MARGIN = 2;

struct DagreNode {
  int width = 0;
  int height = 0;
  int rank = 0;
  int order = 0;
  bool dummy = false;
  bool label_dummy = false;
  std::size_t real = NO_NODE;
  int owner = -1;
  double x = 0.0;
  double y = 0.0;
};

struct Link {
  int node = 0;
  double weight = 1.0;
};

struct OrderEntry {
  int node = -1;
  int cluster = -1;
  std::vector<OrderEntry> children;
  bool has_barycenter = false;
  double barycenter = 0.0;
  double weight = 0.0;
  std::size_t count = 0;
};

struct BarySummary {
  bool has_barycenter = false;
  double barycenter = 0.0;
  double weight = 0.0;
};

struct EdgeSetup {
  bool valid = false;
  bool reversed = false;
  int layout_from = 0;
  int layout_to = 0;
  double weight = 1.0;
  std::string label;
  int label_width = 0;
  std::vector<int> chain;
  int label_dummy = -1;
};

struct RankEdge {
  int from = 0;
  int to = 0;
  int minlen = 1;
  double weight = 1.0;
};


DagreRoute::Point rect_intersect(double cx, double cy, double half_w,
                                 double half_h, DagreRoute::Point toward) {
  auto const dx = toward.x - cx;
  auto const dy = toward.y - cy;
  auto w = half_w;
  auto h = half_h;
  if (w <= 0.0 or h <= 0.0) {
    return { cx, cy };
  }
  if (dx == 0.0 and dy == 0.0) {
    return { cx + w, cy };
  }
  double sx = 0.0;
  double sy = 0.0;
  if (std::abs(dy) * w > std::abs(dx) * h) {
    if (dy < 0.0) {
      h = -h;
    }
    sx = dy == 0.0 ? 0.0 : h * dx / dy;
    sy = h;
  } else {
    if (dx < 0.0) {
      w = -w;
    }
    sx = w;
    sy = dx == 0.0 ? 0.0 : w * dy / dx;
  }
  return { cx + sx, cy + sy };
}

DagreRoute::Point shape_intersect(DagreRoute::Point center, double width,
                                  double height, GraphNodeShape shape,
                                  DagreRoute::Point toward) {
  auto const hw = width / 2.0;
  auto const hh = height / 2.0;
  auto const dx = toward.x - center.x;
  auto const dy = toward.y - center.y;
  if (hw <= 0.0 or hh <= 0.0) {
    return center;
  }
  if (shape == GraphNodeShape::DIAMOND) {
    auto const denom = std::abs(dx) / hw + std::abs(dy) / hh;
    if (denom <= 1e-12) {
      return center;
    }
    auto const t = 1.0 / denom;
    return { center.x + dx * t, center.y + dy * t };
  }
  if (shape == GraphNodeShape::CIRCLE) {
    auto const denom = std::hypot(dx / hw, dy / hh);
    if (denom <= 1e-12) {
      return { center.x + hw, center.y };
    }
    auto const t = 1.0 / denom;
    return { center.x + dx * t, center.y + dy * t };
  }
  return rect_intersect(center.x, center.y, hw, hh, toward);
}


struct BarycenterOrder {
  std::vector<std::vector<int>> layers;
  std::vector<std::vector<Link>> const *preds = nullptr;
  std::vector<std::vector<Link>> const *succs = nullptr;

  long long crossings() const {
    auto total = 0ll;
    auto positions = std::vector<int>(layer_node_count(), 0);
    for (auto const &layer : layers) {
      for (auto j = std::size_t{0}; j < layer.size(); ++j) {
        positions[std::size_t(layer[j])] = int(j);
      }
    }
    for (auto li = std::size_t{0}; li + 1 < layers.size(); ++li) {
      auto pairs = std::vector<std::pair<int, int>>{ };
      for (auto const &node : layers[li]) {
        for (auto const &edge : (*succs)[std::size_t(node)]) {
          if (std::find(layers[li + 1].begin(), layers[li + 1].end(), edge.node) ==
              layers[li + 1].end()) {
            continue;
          }
          pairs.push_back({ positions[std::size_t(node)],
                            positions[std::size_t(edge.node)] });
        }
      }
      for (auto a = std::size_t{0}; a < pairs.size(); ++a) {
        for (auto b = a + 1; b < pairs.size(); ++b) {
          auto const crossed = (pairs[a].first < pairs[b].first and
                                pairs[a].second > pairs[b].second) or
                               (pairs[a].first > pairs[b].first and
                                pairs[a].second < pairs[b].second);
          if (crossed) {
            ++total;
          }
        }
      }
    }
    return total;
  }

  std::size_t layer_node_count() const {
    auto count = std::size_t{0};
    for (auto const &layer : layers) {
      for (auto node : layer) {
        count = std::max(count, std::size_t(node) + 1);
      }
    }
    return count;
  }
};


// Minimum cross separation between two adjacent nodes in a rank, matching
// dagre's sep(): half widths plus half the node or edge separation.
double node_separation(DagreNode const &a, DagreNode const &b,
                       double node_sep, double edge_sep) {
  auto const sum = double(a.width) / 2.0 + double(b.width) / 2.0;
  auto const gap_a = a.dummy ? edge_sep : node_sep;
  auto const gap_b = b.dummy ? edge_sep : node_sep;
  return sum + (gap_a + gap_b) / 2.0;
}

struct BkWorkspace {
  std::vector<DagreNode> const &nodes;
  std::vector<std::vector<int>> const &layers;
  std::vector<std::vector<Link>> const &preds;
  std::vector<std::vector<Link>> const &succs;
  double node_sep = 0.0;
  double edge_sep = 0.0;
  std::set<std::pair<int, int>> conflicts;

  bool has_conflict(int a, int b) const {
    if (a > b) {
      std::swap(a, b);
    }
    return conflicts.contains({ a, b });
  }

  void find_conflicts() {
    for (auto li = std::size_t{1}; li < layers.size(); ++li) {
      auto const prev_len = int(layers[li - 1].size());
      auto k0 = 0;
      auto scan_pos = std::size_t{0};
      for (auto idx = std::size_t{0}; idx < layers[li].size(); ++idx) {
        auto const v = layers[li][idx];
        auto inner = -1;
        if (nodes[std::size_t(v)].dummy) {
          for (auto const &pred : preds[std::size_t(v)]) {
            if (nodes[std::size_t(pred.node)].dummy) {
              inner = pred.node;
              break;
            }
          }
        }
        auto const k1 = inner >= 0 ? nodes[std::size_t(inner)].order : prev_len;
        if (inner >= 0 or idx + 1 == layers[li].size()) {
          for (auto si = scan_pos; si <= idx; ++si) {
            auto const s = layers[li][si];
            auto const s_dummy = nodes[std::size_t(s)].dummy;
            for (auto const &pred : preds[std::size_t(s)]) {
              auto const u = pred.node;
              if (std::size_t(u) >= nodes.size() or
                  nodes[std::size_t(u)].rank != nodes[std::size_t(s)].rank - 1) {
                continue;
              }
              auto const u_pos = nodes[std::size_t(u)].order;
              auto const u_dummy = nodes[std::size_t(u)].dummy;
              if ((u_pos < k0 or k1 < u_pos) and not(u_dummy and s_dummy)) {
                auto a = u;
                auto b = s;
                if (a > b) {
                  std::swap(a, b);
                }
                conflicts.insert({ a, b });
              }
            }
          }
          scan_pos = idx + 1;
          k0 = k1;
        }
      }
    }
  }

  std::vector<double> run() const {
    auto const node_count = nodes.size();
    auto const layer_count = layers.size();
    auto const orientations = 4;
    auto coords = std::vector<std::vector<double>>(
        orientations, std::vector<double>(node_count, 0.0));

    for (auto o = 0; o < orientations; ++o) {
      auto const reverse_layers = o >= 2;
      auto const reverse_inner = (o % 2) == 1;
      auto const oriented_layer = [&](std::size_t index) {
        return reverse_layers ? layer_count - 1 - index : index;
      };
      auto const oriented_node = [&](std::vector<int> const &layer,
                                     std::size_t index) {
        return reverse_inner ? layer[layer.size() - 1 - index] : layer[index];
      };
      auto pos = std::vector<int>(node_count, 0);
      for (auto k = std::size_t{0}; k < layer_count; ++k) {
        auto const li = oriented_layer(k);
        auto const &layer = layers[li];
        for (auto j = std::size_t{0}; j < layer.size(); ++j) {
          pos[std::size_t(oriented_node(layer, j))] = int(j);
        }
      }

      auto root = std::vector<int>(node_count);
      auto align = std::vector<int>(node_count);
      for (auto i = std::size_t{0}; i < node_count; ++i) {
        root[i] = int(i);
        align[i] = int(i);
      }
      for (auto k = std::size_t{0}; k < layer_count; ++k) {
        auto const li = oriented_layer(k);
        auto const &layer = layers[li];
        auto prev_idx = -1;
        for (auto j = std::size_t{0}; j < layer.size(); ++j) {
          auto const v = oriented_node(layer, j);
          auto const &links = reverse_layers ? succs[std::size_t(v)]
                                             : preds[std::size_t(v)];
          if (links.empty()) {
            continue;
          }
          auto neighbors = std::vector<int>{ };
          neighbors.reserve(links.size());
          for (auto const &link : links) {
            if (std::size_t(link.node) < node_count) {
              neighbors.push_back(link.node);
            }
          }
          if (neighbors.empty()) {
            continue;
          }
          std::stable_sort(neighbors.begin(), neighbors.end(),
                           [&](int a, int b) {
                             return pos[std::size_t(a)] < pos[std::size_t(b)];
                           });
          auto const lower = (neighbors.size() - 1) / 2;
          auto const upper = neighbors.size() / 2;
          auto candidates = std::vector<int>{ neighbors[lower] };
          if (upper != lower) {
            candidates.push_back(neighbors[upper]);
          }
          for (auto w : candidates) {
            auto const w_pos = pos[std::size_t(w)];
            if (align[std::size_t(v)] == v and prev_idx < w_pos and
                not has_conflict(v, w)) {
              align[std::size_t(w)] = v;
              align[std::size_t(v)] = root[std::size_t(w)];
              root[std::size_t(v)] = root[std::size_t(w)];
              prev_idx = w_pos;
            }
          }
        }
      }

      auto block_of_root = std::vector<int>(node_count, -1);
      auto block_count = 0;
      auto ensure_block = [&](int r) {
        if (block_of_root[std::size_t(r)] < 0) {
          block_of_root[std::size_t(r)] = block_count++;
        }
        return block_of_root[std::size_t(r)];
      };
      auto block_weight = std::map<std::pair<int, int>, double>{ };
      for (auto k = std::size_t{0}; k < layer_count; ++k) {
        auto const li = oriented_layer(k);
        auto const &layer = layers[li];
        auto previous = -1;
        for (auto j = std::size_t{0}; j < layer.size(); ++j) {
          auto const v = oriented_node(layer, j);
          auto const v_block = ensure_block(root[std::size_t(v)]);
          if (previous >= 0) {
            auto const u_block = ensure_block(root[std::size_t(previous)]);
            auto const separation = node_separation(
                nodes[std::size_t(v)], nodes[std::size_t(previous)], node_sep,
                edge_sep);
            auto key = std::pair{ u_block, v_block };
            auto found = block_weight.find(key);
            if (found == block_weight.end()) {
              block_weight.emplace(key, separation);
            } else {
              found->second = std::max(found->second, separation);
            }
          }
          previous = v;
        }
      }
      auto block_preds = std::vector<std::vector<std::pair<int, double>>>(
          std::size_t(block_count));
      auto block_succs = std::vector<std::vector<std::pair<int, double>>>(
          std::size_t(block_count));
      for (auto const &[key, weight] : block_weight) {
        block_preds[std::size_t(key.second)].push_back({ key.first, weight });
        block_succs[std::size_t(key.first)].push_back({ key.second, weight });
      }
      auto bx = std::vector<double>(std::size_t(block_count), 0.0);
      for (auto iteration = 0; iteration < block_count * 2 + 8; ++iteration) {
        auto changed = false;
        for (auto b = 0; b < block_count; ++b) {
          auto best = bx[std::size_t(b)];
          for (auto const &[pred, weight] : block_preds[std::size_t(b)]) {
            best = std::max(best, bx[std::size_t(pred)] + weight);
          }
          if (best > bx[std::size_t(b)] + 1e-9) {
            bx[std::size_t(b)] = best;
            changed = true;
          }
        }
        if (not changed) {
          break;
        }
      }
      for (auto iteration = 0; iteration < block_count * 2 + 8; ++iteration) {
        auto changed = false;
        for (auto b = block_count - 1; b >= 0; --b) {
          auto best = std::numeric_limits<double>::infinity();
          for (auto const &[succ, weight] : block_succs[std::size_t(b)]) {
            best = std::min(best, bx[std::size_t(succ)] - weight);
          }
          if (std::isfinite(best) and best > bx[std::size_t(b)] + 1e-9) {
            bx[std::size_t(b)] = best;
            changed = true;
          }
        }
        if (not changed) {
          break;
        }
      }
      for (auto v = std::size_t{0}; v < node_count; ++v) {
        auto const block = block_of_root[std::size_t(root[v])];
        auto x = block >= 0 ? bx[std::size_t(block)] : 0.0;
        if (reverse_inner) {
          x = -x;
        }
        coords[std::size_t(o)][v] = x;
      }
    }

    auto best = 0;
    auto best_width = std::numeric_limits<double>::infinity();
    for (auto o = 0; o < orientations; ++o) {
      auto min_x = std::numeric_limits<double>::infinity();
      auto max_x = -std::numeric_limits<double>::infinity();
      for (auto v = std::size_t{0}; v < node_count; ++v) {
        auto const half = double(nodes[v].width) / 2.0;
        max_x = std::max(max_x, coords[std::size_t(o)][v] + half);
        min_x = std::min(min_x, coords[std::size_t(o)][v] - half);
      }
      auto const width = max_x - min_x;
      if (width < best_width) {
        best_width = width;
        best = o;
      }
    }
    auto best_min = std::numeric_limits<double>::infinity();
    auto best_max = -std::numeric_limits<double>::infinity();
    for (auto v = std::size_t{0}; v < node_count; ++v) {
      best_min = std::min(best_min, coords[std::size_t(best)][v]);
      best_max = std::max(best_max, coords[std::size_t(best)][v]);
    }
    for (auto o = 0; o < orientations; ++o) {
      auto min_x = std::numeric_limits<double>::infinity();
      auto max_x = -std::numeric_limits<double>::infinity();
      for (auto v = std::size_t{0}; v < node_count; ++v) {
        min_x = std::min(min_x, coords[std::size_t(o)][v]);
        max_x = std::max(max_x, coords[std::size_t(o)][v]);
      }
      auto const delta = (o % 2) == 1 ? best_max - max_x : best_min - min_x;
      if (delta != 0.0) {
        for (auto &x : coords[std::size_t(o)]) {
          x += delta;
        }
      }
    }
    auto result = std::vector<double>(node_count, 0.0);
    for (auto v = std::size_t{0}; v < node_count; ++v) {
      auto values = std::vector<double>{ coords[0][v], coords[1][v],
                                         coords[2][v], coords[3][v] };
      std::sort(values.begin(), values.end());
      result[v] = (values[1] + values[2]) / 2.0;
    }
    return result;
  }
};

std::vector<std::size_t> undirected_ranks(Graph const &graph) {
  auto const n = graph.get_nodes().size();
  auto ranks = std::vector<std::size_t>(n, 0);
  auto adjacency = std::vector<std::vector<std::size_t>>(n);
  for (auto const &edge : graph.get_edges()) {
    if (edge.from == edge.to or edge.from >= n or edge.to >= n) {
      continue;
    }
    adjacency[edge.from].push_back(edge.to);
    adjacency[edge.to].push_back(edge.from);
  }
  auto visited = std::vector<bool>(n, false);
  for (auto root = std::size_t{0}; root < n; ++root) {
    if (visited[root]) {
      continue;
    }
    visited[root] = true;
    ranks[root] = 0;
    auto queue = std::vector<std::size_t>{ root };
    for (auto head = std::size_t{0}; head < queue.size(); ++head) {
      auto const current = queue[head];
      for (auto next : adjacency[current]) {
        if (not visited[next]) {
          visited[next] = true;
          ranks[next] = ranks[current] + 1;
          queue.push_back(next);
        }
      }
    }
  }
  return ranks;
}

std::vector<bool> back_edges(Graph const &graph) {
  auto const n = graph.get_nodes().size();
  auto const &edges = graph.get_edges();
  auto adjacency = std::vector<std::vector<std::pair<std::size_t, std::size_t>>>(
      n);
  for (auto i = std::size_t{0}; i < edges.size(); ++i) {
    auto const &edge = edges[i];
    if (edge.from != edge.to and edge.from < n and edge.to < n) {
      adjacency[edge.from].push_back({ edge.to, i });
    }
  }
  auto reversed = std::vector<bool>(edges.size(), false);
  auto state = std::vector<std::uint8_t>(n, 0);
  auto visit = [&](auto &&self, std::size_t node) -> void {
    state[node] = 1;
    for (auto const &[next, edge_index] : adjacency[node]) {
      if (state[next] == 1) {
        reversed[edge_index] = true;
      } else if (state[next] == 0) {
        self(self, next);
      }
    }
    state[node] = 2;
  };
  for (auto i = std::size_t{0}; i < n; ++i) {
    if (state[i] == 0) {
      visit(visit, i);
    }
  }
  return reversed;
}

} // namespace

DagreOutput dagre_layout(Graph const &graph, LayoutOptions const &options,
                         std::vector<int> const &widths,
                         std::vector<int> const &heights) {
  auto output = DagreOutput{ };
  auto const n = graph.get_nodes().size();
  auto const &edges = graph.get_edges();
  if (n == 0) {
    return output;
  }
  auto const down = options.flow == FlowDirection::DOWN;
  auto nodes = std::vector<DagreNode>(n);
  for (auto i = std::size_t{0}; i < n; ++i) {
    nodes[i].width = down ? widths[i] : heights[i];
    nodes[i].height = down ? heights[i] : widths[i];
    nodes[i].real = i;
  }

  auto setup = std::vector<EdgeSetup>(edges.size());
  auto directed = graph.is_directed();
  auto reversed = directed ? back_edges(graph) : std::vector<bool>(edges.size(), false);
  auto ranks = std::vector<int>(n, 0);
  auto rank_edges = std::vector<RankEdge>{ };

  if (not directed) {
    auto bfs = undirected_ranks(graph);
    for (auto i = std::size_t{0}; i < n; ++i) {
      ranks[i] = int(bfs[i]);
    }
  }

  for (auto i = std::size_t{0}; i < edges.size(); ++i) {
    auto const &edge = edges[i];
    if (edge.from >= n or edge.to >= n or edge.from == edge.to) {
      continue;
    }
    auto info = EdgeSetup{ };
    info.valid = true;
    info.weight = edge.weight > 0.0 ? edge.weight : 1.0;
    info.label = edge.label;
    if (directed) {
      info.reversed = reversed[i];
      info.layout_from = int(info.reversed ? edge.to : edge.from);
      info.layout_to = int(info.reversed ? edge.from : edge.to);
      rank_edges.push_back({ info.layout_from, info.layout_to, 2, info.weight });
    } else {
      auto from = edge.from;
      auto to = edge.to;
      if (ranks[from] > ranks[to] or
          (ranks[from] == ranks[to] and from > to)) {
        std::swap(from, to);
      }
      info.layout_from = int(from);
      info.layout_to = int(to);
      if (ranks[from] != ranks[to]) {
        rank_edges.push_back({ info.layout_from, info.layout_to, 1, info.weight });
      }
    }
    setup[i] = std::move(info);
  }

  if (directed) {
    auto indegree = std::vector<int>(n, 0);
    auto adjacency = std::vector<std::vector<std::size_t>>(n);
    for (auto r = std::size_t{0}; r < rank_edges.size(); ++r) {
      adjacency[std::size_t(rank_edges[r].from)].push_back(r);
      ++indegree[std::size_t(rank_edges[r].to)];
    }
    auto ready = std::vector<int>{ };
    for (auto i = 0; i < int(n); ++i) {
      if (indegree[std::size_t(i)] == 0) {
        ready.push_back(i);
      }
    }
    for (auto head = std::size_t{0}; head < ready.size(); ++head) {
      auto const u = ready[head];
      for (auto r : adjacency[std::size_t(u)]) {
        auto const &re = rank_edges[r];
        ranks[std::size_t(re.to)] =
            std::max(ranks[std::size_t(re.to)],
                     ranks[std::size_t(u)] + re.minlen);
        if (--indegree[std::size_t(re.to)] == 0) {
          ready.push_back(re.to);
        }
      }
    }
    auto preds = std::vector<std::vector<std::pair<int, RankEdge const *>>>(
        n);
    auto succs = std::vector<std::vector<std::pair<int, RankEdge const *>>>(
        n);
    for (auto const &re : rank_edges) {
      preds[std::size_t(re.to)].push_back({ re.from, &re });
      succs[std::size_t(re.from)].push_back({ re.to, &re });
    }
    for (auto iteration = 0; iteration < 200; ++iteration) {
      auto changed = false;
      for (auto v = 0; v < int(n); ++v) {
        auto lower = 0;
        auto upper = std::numeric_limits<int>::max();
        auto net = 0.0;
        for (auto const &[pred, re] : preds[std::size_t(v)]) {
          lower = std::max(lower, ranks[std::size_t(pred)] + re->minlen);
          net += re->weight;
        }
        for (auto const &[succ, re] : succs[std::size_t(v)]) {
          upper = std::min(upper, ranks[std::size_t(succ)] - re->minlen);
          net -= re->weight;
        }
        if (upper < lower) {
          upper = lower;
        }
        auto target = ranks[std::size_t(v)];
        if (net > 1e-9) {
          target = lower;
        } else if (net < -1e-9 and upper != std::numeric_limits<int>::max()) {
          target = upper;
        }
        target = std::clamp(target, lower, upper);
        target = std::max(0, target);
        if (target != ranks[std::size_t(v)]) {
          ranks[std::size_t(v)] = target;
          changed = true;
        }
      }
      if (not changed) {
        break;
      }
    }
    auto min_rank = *std::min_element(ranks.begin(), ranks.end());
    if (min_rank != 0) {
      for (auto &rank : ranks) {
        rank -= min_rank;
      }
    }
  }
  for (auto i = std::size_t{0}; i < n; ++i) {
    nodes[i].rank = ranks[i];
  }

  // Cluster hierarchy and rank spans drive compound ordering: members and the
  // dummy chains touching them stay grouped as one block, outside nodes stay
  // outside it.
  auto const &clusters = graph.get_clusters();
  struct ClusterMeta {
    int parent = -1;
    int depth = 0;
    int min_rank = 0;
    int max_rank = 0;
    bool active = false;
  };
  auto cluster_meta = std::vector<ClusterMeta>(clusters.size());
  auto const in_cluster = [&](std::size_t c, std::size_t v) {
    return std::find(clusters[c].nodes.begin(), clusters[c].nodes.end(), v) !=
           clusters[c].nodes.end();
  };
  for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
    auto min_rank = std::numeric_limits<int>::max();
    auto max_rank = std::numeric_limits<int>::min();
    for (auto node : clusters[c].nodes) {
      if (node >= n) {
        continue;
      }
      min_rank = std::min(min_rank, ranks[node]);
      max_rank = std::max(max_rank, ranks[node]);
    }
    cluster_meta[c].active = min_rank <= max_rank;
    cluster_meta[c].min_rank = min_rank;
    cluster_meta[c].max_rank = max_rank;
  }
  for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
    if (clusters[c].nodes.empty()) {
      continue;
    }
    auto best = clusters.size();
    for (auto p = std::size_t{0}; p < clusters.size(); ++p) {
      if (p == c or clusters[p].nodes.size() <= clusters[c].nodes.size()) {
        continue;
      }
      if (not std::all_of(clusters[c].nodes.begin(), clusters[c].nodes.end(),
                          [&](auto node) { return in_cluster(p, node); })) {
        continue;
      }
      if (best == clusters.size() or
          clusters[p].nodes.size() < clusters[best].nodes.size()) {
        best = p;
      }
    }
    if (best < clusters.size()) {
      cluster_meta[c].parent = int(best);
    }
  }
  for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
    auto depth = 0;
    for (auto p = cluster_meta[c].parent;
         p >= 0 and depth <= int(clusters.size()); p = cluster_meta[std::size_t(p)].parent) {
      ++depth;
    }
    cluster_meta[c].depth = depth;
  }
  auto real_owner = std::vector<int>(n, -1);
  for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
    if (not cluster_meta[c].active) {
      continue;
    }
    for (auto node : clusters[c].nodes) {
      if (node >= n) {
        continue;
      }
      auto const current = real_owner[node];
      if (current < 0 or
          cluster_meta[c].depth > cluster_meta[std::size_t(current)].depth or
          (cluster_meta[c].depth == cluster_meta[std::size_t(current)].depth and
           clusters[c].nodes.size() < clusters[std::size_t(current)].nodes.size())) {
        real_owner[node] = int(c);
      }
    }
  }
  for (auto i = std::size_t{0}; i < n; ++i) {
    nodes[i].owner = real_owner[i];
  }
  auto dummy_owner = [&](int from, int to, int rank) {
    auto best = -1;
    for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
      if (not cluster_meta[c].active or rank < cluster_meta[c].min_rank or
          rank > cluster_meta[c].max_rank) {
        continue;
      }
      if (not(in_cluster(c, std::size_t(from)) or in_cluster(c, std::size_t(to)))) {
        continue;
      }
      if (best < 0 or
          cluster_meta[c].depth > cluster_meta[std::size_t(best)].depth or
          (cluster_meta[c].depth == cluster_meta[std::size_t(best)].depth and
           clusters[c].nodes.size() < clusters[std::size_t(best)].nodes.size())) {
        best = int(c);
      }
    }
    return best;
  };

  // Normalize every edge into a chain of rank-adjacent dummy nodes. Labeled
  // edges place a sized label dummy at the middle rank of their span.
  auto const max_label_cells =
      options.max_edge_label_width > 0 ? options.max_edge_label_width : 0;
  for (auto i = std::size_t{0}; i < setup.size(); ++i) {
    if (not setup[i].valid) {
      continue;
    }
    auto &info = setup[i];
    auto const from_rank = nodes[std::size_t(info.layout_from)].rank;
    auto const to_rank = nodes[std::size_t(info.layout_to)].rank;
    if (to_rank < from_rank) {
      continue;
    }
    auto const label_cells = graph_label_width(info.label, max_label_cells);
    info.label_width = label_cells;
    auto const has_label = not info.label.empty();
    info.chain.push_back(info.layout_from);
    if (to_rank > from_rank) {
      auto const label_rank = from_rank + (to_rank - from_rank) / 2;
      for (auto rank = from_rank + 1; rank < to_rank; ++rank) {
        auto node = DagreNode{ };
        node.rank = rank;
        node.dummy = true;
        node.order = 0;
        node.owner = dummy_owner(info.layout_from, info.layout_to, rank);
        if (has_label and rank == label_rank) {
          node.label_dummy = true;
          node.width = label_cells + 2 * GRAPH_EDGE_LABEL_PADDING;
          node.height = 1;
          info.label_dummy = int(nodes.size());
        }
        info.chain.push_back(int(nodes.size()));
        nodes.push_back(node);
      }
    }
    info.chain.push_back(info.layout_to);
  }

  auto const node_count = nodes.size();
  auto max_rank = 0;
  for (auto const &node : nodes) {
    max_rank = std::max(max_rank, node.rank);
  }
  auto layers = std::vector<std::vector<int>>(std::size_t(max_rank) + 1);
  auto preds = std::vector<std::vector<Link>>(node_count);
  auto succs = std::vector<std::vector<Link>>(node_count);
  for (auto i = std::size_t{0}; i < node_count; ++i) {
    nodes[i].order = int(layers[std::size_t(nodes[i].rank)].size());
    layers[std::size_t(nodes[i].rank)].push_back(int(i));
  }
  for (auto const &info : setup) {
    if (not info.valid or info.chain.size() < 2) {
      continue;
    }
    for (auto k = std::size_t{0}; k + 1 < info.chain.size(); ++k) {
      auto const from = info.chain[k];
      auto const to = info.chain[k + 1];
      if (nodes[std::size_t(from)].rank >= nodes[std::size_t(to)].rank) {
        continue;
      }
      succs[std::size_t(from)].push_back({ to, info.weight });
      preds[std::size_t(to)].push_back({ from, info.weight });
    }
  }

  // Barycenter crossing reduction with cluster blocks kept contiguous and
  // best-layering retention.
  auto positions = std::vector<int>(node_count, 0);
  auto order_of = [&] {
    for (auto const &layer : layers) {
      for (auto j = std::size_t{0}; j < layer.size(); ++j) {
        positions[std::size_t(layer[j])] = int(j);
        nodes[std::size_t(layer[j])].order = int(j);
      }
    }
  };
  auto build_order_tree = [&](std::vector<int> const &layer) {
    auto root = std::vector<OrderEntry>{ };
    for (auto v : layer) {
      auto path = std::vector<int>{ };
      for (auto c = nodes[std::size_t(v)].owner; c >= 0;
           c = cluster_meta[std::size_t(c)].parent) {
        path.push_back(c);
      }
      std::reverse(path.begin(), path.end());
      auto *list = &root;
      for (auto c : path) {
        OrderEntry *block = nullptr;
        for (auto &entry : *list) {
          if (entry.cluster == c) {
            block = &entry;
            break;
          }
        }
        if (block == nullptr) {
          auto entry = OrderEntry{ };
          entry.cluster = c;
          list->push_back(std::move(entry));
          block = &list->back();
        }
        list = &block->children;
      }
      auto leaf = OrderEntry{ };
      leaf.node = v;
      list->push_back(std::move(leaf));
    }
    return root;
  };
  auto flatten_entries = [&](auto &&self, std::vector<OrderEntry> const &entries,
                             std::vector<int> &out) -> void {
    for (auto const &entry : entries) {
      if (entry.node >= 0) {
        out.push_back(entry.node);
      } else {
        self(self, entry.children, out);
      }
    }
  };
  auto sort_entries = [&](auto &&self, std::vector<OrderEntry> &entries,
                          std::vector<std::vector<Link>> const &links,
                          bool bias_right) -> BarySummary {
    for (auto &entry : entries) {
      if (entry.node >= 0) {
        auto sum = 0.0;
        auto weight = 0.0;
        for (auto const &link : links[std::size_t(entry.node)]) {
          sum += link.weight * double(positions[std::size_t(link.node)]);
          weight += link.weight;
        }
        entry.has_barycenter = weight > 0.0;
        entry.barycenter = entry.has_barycenter ? sum / weight : 0.0;
        entry.weight = weight;
        entry.count = 1;
      } else {
        auto const summary = self(self, entry.children, links, bias_right);
        entry.has_barycenter = summary.has_barycenter;
        entry.barycenter = summary.barycenter;
        entry.weight = summary.weight;
        entry.count = 0;
        for (auto const &child : entry.children) {
          entry.count += child.count;
        }
      }
    }
    auto sortable = std::vector<std::size_t>{ };
    auto unsortable = std::vector<std::size_t>{ };
    for (auto i = std::size_t{0}; i < entries.size(); ++i) {
      if (entries[i].has_barycenter) {
        sortable.push_back(i);
      } else {
        unsortable.push_back(i);
      }
    }
    std::stable_sort(sortable.begin(), sortable.end(), [&](auto a, auto b) {
      if (entries[a].barycenter != entries[b].barycenter) {
        return entries[a].barycenter < entries[b].barycenter;
      }
      return bias_right ? a > b : a < b;
    });
    std::sort(unsortable.begin(), unsortable.end());
    auto result = std::vector<OrderEntry>{ };
    result.reserve(entries.size());
    auto cursor = std::size_t{0};
    auto index = std::size_t{0};
    auto consume_unsortable = [&] {
      while (cursor < unsortable.size() and unsortable[cursor] <= index) {
        result.push_back(std::move(entries[unsortable[cursor]]));
        ++cursor;
        ++index;
      }
    };
    auto sum = 0.0;
    auto weight = 0.0;
    consume_unsortable();
    for (auto i : sortable) {
      index += entries[i].count;
      sum += entries[i].barycenter * entries[i].weight;
      weight += entries[i].weight;
      result.push_back(std::move(entries[i]));
      consume_unsortable();
    }
    entries = std::move(result);
    return { weight > 0.0, weight > 0.0 ? sum / weight : 0.0, weight };
  };
  auto sort_layer = [&](std::vector<int> &layer,
                        std::vector<std::vector<Link>> const &links,
                        bool bias_right) {
    auto entries = build_order_tree(layer);
    sort_entries(sort_entries, entries, links, bias_right);
    auto sorted = std::vector<int>{ };
    sorted.reserve(layer.size());
    flatten_entries(flatten_entries, entries, sorted);
    layer = std::move(sorted);
    for (auto j = std::size_t{0}; j < layer.size(); ++j) {
      positions[std::size_t(layer[j])] = int(j);
    }
  };
  for (auto &layer : layers) {
    auto entries = build_order_tree(layer);
    auto grouped = std::vector<int>{ };
    grouped.reserve(layer.size());
    flatten_entries(flatten_entries, entries, grouped);
    layer = std::move(grouped);
  }
  order_of();
  auto best_layers = layers;
  auto best_cross = BarycenterOrder{ layers, &preds, &succs }.crossings();
  auto no_improve = 0;
  for (auto round = 0; round < 12 and no_improve < 4; ++round) {
    for (auto r = std::size_t{1}; r < layers.size(); ++r) {
      sort_layer(layers[r], preds, false);
    }
    for (auto r = layers.size(); r-- > 1;) {
      sort_layer(layers[r - 1], succs, false);
    }
    order_of();
    auto const cross = BarycenterOrder{ layers, &preds, &succs }.crossings();
    if (cross < best_cross) {
      best_cross = cross;
      best_layers = layers;
      no_improve = 0;
    } else {
      ++no_improve;
    }
  }
  layers = best_layers;
  order_of();

  // Cross-axis coordinates via Brandes-Kopf horizontal compaction.
  auto bk = BkWorkspace{ nodes, layers, preds, succs,
                         double(options.node_spacing),
                         std::max(0.5, double(options.node_spacing) / 2.0) };
  bk.find_conflicts();
  auto const xs = bk.run();
  for (auto i = std::size_t{0}; i < node_count; ++i) {
    nodes[i].x = xs[i];
  }

  // Main-axis coordinates by rank height and spacing. Directed edges span two
  // ranks (minimum length 2), so the half-step yields one layer_spacing gap.
  auto const rank_sep = directed ? double(options.layer_spacing) / 2.0
                                 : double(options.layer_spacing);
  auto previous_y = 0.0;
  for (auto r = std::size_t{0}; r < layers.size(); ++r) {
    auto max_height = 0;
    for (auto node : layers[r]) {
      max_height = std::max(max_height, nodes[std::size_t(node)].height);
    }
    auto const center_y = previous_y + double(max_height) / 2.0;
    for (auto node : layers[r]) {
      nodes[std::size_t(node)].y = center_y;
    }
    previous_y += double(max_height);
    if (r + 1 < layers.size()) {
      previous_y += rank_sep;
    }
  }

  // Cluster bounds from their placed members, expanded by the border/title
  // padding. Clusters keep the graph's nesting through their member sets.
  struct ContinuousRect {
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
  };
  auto owned_by_cluster = [&](int owner, std::size_t c) {
    for (auto p = owner; p >= 0;
         p = cluster_meta[std::size_t(p)].parent) {
      if (std::size_t(p) == c) {
        return true;
      }
    }
    return false;
  };
  // Bounds include the dummies the cluster owns (edge bends and label pills),
  // so a label assigned to the cluster sits inside its border instead of on
  // it.
  auto cluster_rect = [&](std::size_t c) -> std::optional<ContinuousRect> {
    auto rect = std::optional<ContinuousRect>{ };
    for (auto i = std::size_t{0}; i < nodes.size(); ++i) {
      auto const &placed = nodes[i];
      auto const included = placed.dummy
          ? owned_by_cluster(placed.owner, c)
          : (placed.real < n and in_cluster(c, placed.real));
      if (not included) {
        continue;
      }
      auto const left = placed.x - double(placed.width) / 2.0;
      auto const top = placed.y - double(placed.height) / 2.0;
      auto const right = placed.x + double(placed.width) / 2.0;
      auto const bottom = placed.y + double(placed.height) / 2.0;
      if (not rect) {
        rect = ContinuousRect{ left, top, right, bottom };
      } else {
        rect->left = std::min(rect->left, left);
        rect->top = std::min(rect->top, top);
        rect->right = std::max(rect->right, right);
        rect->bottom = std::max(rect->bottom, bottom);
      }
    }
    return rect;
  };

  auto const cluster_pad = 2.0;
  auto const cluster_top_pad = 2.0;
  auto const cluster_bottom_pad = 1.0;
  for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
    auto rect = cluster_rect(c);
    if (not rect) {
      continue;
    }
    rect->left -= cluster_pad;
    rect->right += cluster_pad;
    rect->top -= cluster_top_pad;
    rect->bottom += cluster_bottom_pad;
    // Keep non-member nodes outside the cluster box in ranks it spans.
    for (auto v = std::size_t{0}; v < n; ++v) {
      if (std::find(clusters[c].nodes.begin(), clusters[c].nodes.end(), v) !=
          clusters[c].nodes.end()) {
        continue;
      }
      auto &node = nodes[v];
      auto const main_range = node.y >= rect->top and node.y <= rect->bottom;
      if (not main_range) {
        continue;
      }
      auto const left = node.x - double(node.width) / 2.0;
      auto const right = node.x + double(node.width) / 2.0;
      if (right <= rect->left - double(options.node_spacing) or
          left >= rect->right + double(options.node_spacing)) {
        continue;
      }
      if (node.x < (rect->left + rect->right) / 2.0) {
        node.x = rect->left - double(options.node_spacing) -
                 double(node.width) / 2.0;
      } else {
        node.x = rect->right + double(options.node_spacing) +
                 double(node.width) / 2.0;
      }
    }
  }

  // Translate so the top-left sits at the layout margin.
  auto min_x = std::numeric_limits<double>::infinity();
  auto min_y = std::numeric_limits<double>::infinity();
  for (auto const &node : nodes) {
    min_x = std::min(min_x, node.x - double(node.width) / 2.0);
    min_y = std::min(min_y, node.y - double(node.height) / 2.0);
  }
  for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
    if (auto rect = cluster_rect(c)) {
      min_x = std::min(min_x, rect->left - cluster_pad);
      min_y = std::min(min_y, rect->top - cluster_top_pad);
    }
  }
  auto const dx = double(MARGIN) - min_x;
  auto const dy = double(MARGIN) - min_y;
  for (auto &node : nodes) {
    node.x += dx;
    node.y += dy;
  }

  output.nodes.resize(n);
  output.ranks.resize(n);
  for (auto i = std::size_t{0}; i < n; ++i) {
    auto const &node = nodes[i];
    auto const left = node.x - double(node.width) / 2.0;
    auto const top = node.y - double(node.height) / 2.0;
    output.ranks[i] = std::size_t(std::max(0, node.rank));
    if (down) {
      output.nodes[i] = Rectangle{ int(std::lround(left)),
                                   int(std::lround(top)), widths[i], heights[i] };
    } else {
      output.nodes[i] = Rectangle{ int(std::lround(top)),
                                   int(std::lround(left)), widths[i], heights[i] };
    }
  }
  for (auto c = std::size_t{0}; c < clusters.size(); ++c) {
    auto const rect = cluster_rect(c);
    if (not rect) {
      continue;
    }
    auto const left = rect->left - cluster_pad;
    auto const top = rect->top - cluster_top_pad;
    auto const right = rect->right + cluster_pad;
    auto const bottom = rect->bottom + cluster_bottom_pad;
    auto bounds = Rectangle{ };
    if (down) {
      auto const x = int(std::lround(left));
      auto const y = int(std::lround(top));
      bounds = Rectangle{ x, y, int(std::lround(right)) - x,
                          int(std::lround(bottom)) - y };
    } else {
      auto const x = int(std::lround(top));
      auto const y = int(std::lround(left));
      bounds = Rectangle{ x, y, int(std::lround(bottom)) - x,
                          int(std::lround(right)) - y };
    }
    output.clusters.push_back(GraphClusterPlacement{ bounds, c });
  }

  auto const shape_of = [&](int real) {
    auto const &node = graph.get_nodes()[std::size_t(real)];
    return node.shape.value_or(options.rounded_nodes ? GraphNodeShape::ROUNDED
                                                     : GraphNodeShape::SQUARE);
  };
  auto const internal_center = [&](int node_id) {
    auto const &node = nodes[std::size_t(node_id)];
    return DagreRoute::Point{ node.x, node.y };
  };
  auto const to_scene_point = [&](DagreRoute::Point point) {
    return down ? point : DagreRoute::Point{ point.y, point.x };
  };

  output.routes.resize(edges.size());
  for (auto i = std::size_t{0}; i < edges.size(); ++i) {
    auto const &info = setup[i];
    if (not info.valid) {
      continue;
    }
    auto const from_id = info.layout_from;
    auto const to_id = info.layout_to;
    auto interior = std::vector<DagreRoute::Point>{ };
    for (auto k = std::size_t{1}; k + 1 < info.chain.size(); ++k) {
      interior.push_back(internal_center(info.chain[k]));
    }
    auto const source_center = internal_center(from_id);
    auto const target_center = internal_center(to_id);
    auto const direction_to = interior.empty() ? target_center : interior.front();
    auto const direction_back = interior.empty() ? source_center : interior.back();
    auto const &from_node = nodes[std::size_t(from_id)];
    auto const &to_node = nodes[std::size_t(to_id)];
    auto const source_anchor = shape_intersect(
        source_center, double(from_node.width), double(from_node.height),
        shape_of(from_id), direction_to);
    auto const target_anchor = shape_intersect(
        target_center, double(to_node.width), double(to_node.height),
        shape_of(to_id), direction_back);
    auto points = std::vector<DagreRoute::Point>{ source_anchor };
    for (auto const &point : interior) {
      points.push_back(point);
    }
    points.push_back(target_anchor);
    if (info.reversed) {
      std::reverse(points.begin(), points.end());
    }
    auto scene_points = std::vector<DagreRoute::Point>{ };
    scene_points.reserve(points.size());
    for (auto const &point : points) {
      scene_points.push_back(to_scene_point(point));
    }
    output.routes[i].points = std::move(scene_points);
    output.routes[i].has_label = info.label_dummy >= 0;
    if (info.label_dummy >= 0) {
      output.routes[i].label_anchor =
          to_scene_point(internal_center(info.label_dummy));
    }
  }

  auto max_right = 0;
  auto max_bottom = 0;
  for (auto const &box : output.nodes) {
    max_right = std::max(max_right, box.right());
    max_bottom = std::max(max_bottom, box.bottom());
  }
  for (auto const &cluster : output.clusters) {
    max_right = std::max(max_right, cluster.bounds.right());
    max_bottom = std::max(max_bottom, cluster.bounds.bottom());
  }
  output.size = Dimension{ max_right + MARGIN, max_bottom + MARGIN };
  return output;
}

} // namespace tui::graph::detail
