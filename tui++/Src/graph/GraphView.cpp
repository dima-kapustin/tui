#include <tui++/graph/GraphView.h>

#include <tui++/Clipboard.h>
#include <tui++/graph/GraphPopupMenu.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/graph/GraphViewUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace tui {

namespace {

struct LabelEntry {
  GraphView::LabelTarget target;
  int y = 0;
  int x = 0;
};

bool target_valid(GraphScene const &scene, GraphView::LabelTarget target) {
  if (target.kind == GraphView::LabelKind::NODE) {
    return target.index < scene.nodes.size() and not scene.nodes[target.index].label.empty();
  }
  if (target.kind == GraphView::LabelKind::EDGE) {
    return target.index < scene.edges.size() and not scene.edges[target.index].label.empty();
  }
  return false;
}

Rectangle label_bounds(GraphScene const &scene, GraphView::LabelTarget target) {
  if (target.kind == GraphView::LabelKind::NODE and target.index < scene.nodes.size()) {
    return scene.nodes[target.index].bounds;
  }
  if (target.kind == GraphView::LabelKind::EDGE and target.index < scene.edges.size()) {
    return graph_edge_label_bounds(scene.edges[target.index]);
  }
  return { };
}

std::string const& label_text(GraphScene const &scene, GraphView::LabelTarget target) {
  static auto const empty = std::string { };
  if (target.kind == GraphView::LabelKind::NODE and target.index < scene.nodes.size()) {
    return scene.nodes[target.index].label;
  }
  if (target.kind == GraphView::LabelKind::EDGE and target.index < scene.edges.size()) {
    return scene.edges[target.index].label;
  }
  return empty;
}


// Labels in visual reading order: top to bottom, then left to right. Ties
// keep node labels before edge labels and each kind in scene order.
std::vector<GraphView::LabelTarget> ordered_labels(GraphScene const &scene) {
  auto entries = std::vector<LabelEntry> { };
  entries.reserve(scene.nodes.size() + scene.edges.size());
  for (auto i = std::size_t { 0 }; i < scene.nodes.size(); ++i) {
    auto const &node = scene.nodes[i];
    if (not node.label.empty()) {
      entries.push_back({ { GraphView::LabelKind::NODE, i }, node.bounds.y, node.bounds.x });
    }
  }
  for (auto i = std::size_t { 0 }; i < scene.edges.size(); ++i) {
    auto const &edge = scene.edges[i];
    if (not edge.label.empty()) {
      auto const bounds = graph_edge_label_bounds(edge);
      entries.push_back({ { GraphView::LabelKind::EDGE, i }, bounds.y, bounds.x });
    }
  }
  std::stable_sort(entries.begin(), entries.end(), [](LabelEntry const &a, LabelEntry const &b) {
    if (a.y != b.y) {
      return a.y < b.y;
    }
    return a.x < b.x;
  });
  auto result = std::vector<GraphView::LabelTarget> { };
  result.reserve(entries.size());
  for (auto const &entry : entries) {
    result.push_back(entry.target);
  }
  return result;
}

void normalize_indices(std::vector<std::size_t> &indices) {
  std::sort(indices.begin(), indices.end());
  indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
}

bool contains_index(std::vector<std::size_t> const &indices, std::size_t index) {
  return std::binary_search(indices.begin(), indices.end(), index);
}

bool grid_point(int x, int y, int &gx, int &gy) {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return false;
  }
  auto const cw = std::max(1, metrics->get_char_width('M'));
  auto const ch = std::max(1, metrics->get_line_height());
  gx = x / cw;
  gy = y / ch;
  return true;
}

}


GraphView::GraphView() {
  set_name("graph view");
}

void GraphView::set_scene(std::shared_ptr<GraphScene const> new_scene, bool request_revalidate) {
  set_scene_with_selection(std::move(new_scene), { }, { }, request_revalidate);
}

void GraphView::set_scene_with_selection(std::shared_ptr<GraphScene const> new_scene,
                                         LabelTarget selection_anchor, LabelTarget selection_caret,
                                         bool request_revalidate) {
  auto const had_selection = has_selection();
  auto const had_pending_edge = this->pending_edge.kind != LabelKind::NONE;
  this->scene = std::move(new_scene);
  this->highlight = { };
  this->hover = { };
  this->selection_anchor = { };
  this->selection_caret = { };
  this->pending_edge = { };
  this->context_target = { };
  this->context_point_set = false;
  if (this->scene and target_valid(*this->scene, selection_anchor) and
      target_valid(*this->scene, selection_caret)) {
    this->selection_anchor = selection_anchor;
    this->selection_caret = selection_caret;
  }
  if (auto ui = get_ui()) {
    ui->unregister_drag_observer();
  }
  if (request_revalidate) {
    revalidate();
  } else {
    invalidate();
  }
  repaint();
  if (had_selection or had_pending_edge or has_selection()) {
    fire_event<ChangeEvent>(shared_from_this());
  }
}

Rectangle GraphView::hover_damage(GraphScene const &scene, LabelTarget target) const {
  auto const empty = Rectangle { };
  switch (target.kind) {
  case LabelKind::NONE:
    return empty;
  case LabelKind::NODE:
    if (target.index >= scene.nodes.size()) {
      return empty;
    }
    {
      auto const &node = scene.nodes[target.index];
      if (not graph_node_label_truncated(node)) {
        return empty;
      }
      return node.bounds | graph_node_expanded_bounds(node);
    }
  case LabelKind::EDGE:
    if (target.index >= scene.edges.size()) {
      return empty;
    }
    {
      auto const &edge = scene.edges[target.index];
      if (edge.label.empty() or not graph_edge_label_truncated(edge)) {
        return empty;
      }
      return graph_edge_label_bounds(edge) | graph_edge_label_expanded_bounds(edge);
    }
  }
  return empty;
}

void GraphView::repaint_grid(Rectangle const &rect) {
  if (rect.empty()) {
    return;
  }
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return;
  }
  auto const cw = std::max(1, metrics->get_char_width('M'));
  auto const ch = std::max(1, metrics->get_line_height());
  repaint(rect.x * cw, rect.y * ch, rect.width * cw, rect.height * ch);
}

void GraphView::set_highlight(GraphHighlight next) {
  normalize_indices(next.nodes);
  normalize_indices(next.edges);
  if (next == this->highlight) {
    return;
  }
  this->highlight = std::move(next);
  repaint();
}

void GraphView::clear_highlight() {
  set_highlight({ });
}

bool GraphView::is_node_highlighted(std::size_t index) const {
  return this->scene and index < this->scene->nodes.size() and contains_index(this->highlight.nodes, index);
}

bool GraphView::is_edge_highlighted(std::size_t index) const {
  return this->scene and index < this->scene->edges.size() and contains_index(this->highlight.edges, index);
}

void GraphView::set_highlight_style(std::optional<GraphHighlightStyle> style) {
  if (style == this->highlight_style) {
    return;
  }
  this->highlight_style = std::move(style);
  repaint();
}

void GraphView::set_hover_target(LabelTarget target) {
  if (this->hover == target) {
    return;
  }
  auto const old = this->hover;
  this->hover = target;
  if (this->scene) {
    auto const damage = hover_damage(*this->scene, old) | hover_damage(*this->scene, target);
    repaint_grid(damage);
  }
}

std::optional<GraphView::LabelTarget> GraphView::label_at_point(int x, int y) const {
  auto gx = 0, gy = 0;
  if (not grid_point(x, y, gx, gy)) {
    return std::nullopt;
  }
  return label_at(gx, gy);
}

GraphView::LabelTarget GraphView::hit_test(int x, int y) const {
  if (not this->scene) {
    return { };
  }
  auto gx = 0, gy = 0;
  if (not grid_point(x, y, gx, gy)) {
    return { };
  }

  if (this->hover.kind != LabelKind::NONE and hover_damage(*this->scene, this->hover).contains(gx, gy)) {
    if (this->hover.kind == LabelKind::NODE and this->hover.index < this->scene->nodes.size()) {
      if (graph_node_expanded_bounds(this->scene->nodes[this->hover.index]).contains(gx, gy)) {
        return this->hover;
      }
    } else if (this->hover.kind == LabelKind::EDGE and this->hover.index < this->scene->edges.size()) {
      if (graph_edge_label_expanded_bounds(this->scene->edges[this->hover.index]).contains(gx, gy)) {
        return this->hover;
      }
    }
  }

  for (auto i = std::size_t { 0 }; i < this->scene->nodes.size(); ++i) {
    auto const &node = this->scene->nodes[i];
    if (graph_node_label_truncated(node) and node.bounds.contains(gx, gy)) {
      return { LabelKind::NODE, i };
    }
  }
  for (auto i = std::size_t { 0 }; i < this->scene->edges.size(); ++i) {
    auto const &edge = this->scene->edges[i];
    if (edge.label.empty() or not graph_edge_label_truncated(edge)) {
      continue;
    }
    if (graph_edge_label_bounds(edge).contains(gx, gy)) {
      return { LabelKind::EDGE, i };
    }
  }
  return { };
}

GraphView::LabelTarget GraphView::label_at(int gx, int gy) const {
  if (not this->scene) {
    return { };
  }
  if (this->hover.kind == LabelKind::NODE and this->hover.index < this->scene->nodes.size() and
      graph_node_expanded_bounds(this->scene->nodes[this->hover.index]).contains(gx, gy)) {
    return this->hover;
  }
  if (this->hover.kind == LabelKind::EDGE and this->hover.index < this->scene->edges.size() and
      graph_edge_label_expanded_bounds(this->scene->edges[this->hover.index]).contains(gx, gy)) {
    return this->hover;
  }
  for (auto i = std::size_t { 0 }; i < this->scene->nodes.size(); ++i) {
    auto const &node = this->scene->nodes[i];
    if (not node.label.empty() and node.bounds.contains(gx, gy)) {
      return { LabelKind::NODE, i };
    }
  }
  for (auto i = std::size_t { 0 }; i < this->scene->edges.size(); ++i) {
    auto const &edge = this->scene->edges[i];
    if (not edge.label.empty() and graph_edge_label_bounds(edge).contains(gx, gy)) {
      return { LabelKind::EDGE, i };
    }
  }
  return { };
}

std::vector<GraphView::LabelTarget> GraphView::get_selected_labels() const {
  if (not this->scene or not has_selection()) {
    return { };
  }
  auto const ordered = ordered_labels(*this->scene);
  auto const first = std::find(ordered.begin(), ordered.end(), this->selection_anchor);
  auto const last = std::find(ordered.begin(), ordered.end(), this->selection_caret);
  if (first == ordered.end() or last == ordered.end()) {
    return { };
  }
  if (last < first) {
    return std::vector<LabelTarget>(last, first + 1);
  }
  return std::vector<LabelTarget>(first, last + 1);
}

bool GraphView::is_label_selected(LabelTarget target) const {
  for (auto const &candidate : get_selected_labels()) {
    if (candidate == target) {
      return true;
    }
  }
  return false;
}

void GraphView::select(LabelTarget target, bool extend) {
  if (not this->scene or not target_valid(*this->scene, target)) {
    return;
  }
  if (extend and has_selection() and target_valid(*this->scene, this->selection_anchor)) {
    set_selection(this->selection_anchor, target);
    return;
  }
  set_selection(target, target);
}

void GraphView::set_pending_edge(LabelTarget target) {
  auto next = LabelTarget { };
  if (target.kind == LabelKind::EDGE and this->scene and target.index < this->scene->edges.size()) {
    next = target;
  }
  if (next == this->pending_edge) {
    return;
  }
  this->pending_edge = next;
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

void GraphView::set_selection(LabelTarget anchor, LabelTarget caret) {
  auto const changed = anchor != this->selection_anchor or caret != this->selection_caret;
  auto const had_pending = this->pending_edge.kind != LabelKind::NONE;
  if (not changed and not had_pending) {
    return;
  }
  this->selection_anchor = anchor;
  this->selection_caret = caret;
  this->pending_edge = { };
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

void GraphView::copy() {
  if (not has_selection() or not this->scene) {
    return;
  }
  auto const selected = get_selected_labels();
  if (selected.empty()) {
    return;
  }
  auto result = std::string { };
  auto first = true;
  for (auto const &target : selected) {
    if (not target_valid(*this->scene, target)) {
      continue;
    }
    auto const &text = label_text(*this->scene, target);
    if (text.empty()) {
      continue;
    }
    if (not first) {
      result.push_back('\n');
    }
    result.append(text);
    first = false;
  }
  Clipboard::set_text(result);
}

void GraphView::select_all() {
  if (not this->scene) {
    return;
  }
  auto const ordered = ordered_labels(*this->scene);
  if (ordered.empty()) {
    clear_selection();
    return;
  }
  set_selection(ordered.front(), ordered.back());
}

void GraphView::clear_selection() {
  set_selection({ }, { });
}

GraphView::LabelTarget GraphView::get_context_label() const {
  return this->context_target;
}

bool GraphView::has_context_label() const {
  return this->scene and target_valid(*this->scene, this->context_target);
}

void GraphView::select_label() {
  if (not has_context_label()) {
    return;
  }
  set_selection(this->context_target, this->context_target);
}

void GraphView::copy_label() {
  if (not has_context_label()) {
    return;
  }
  Clipboard::set_text(label_text(*this->scene, this->context_target));
}

Point GraphView::get_popup_menu_location() const {
  if (this->context_point_set) {
    return this->context_point;
  }
  if (not this->scene) {
    return { };
  }
  auto const selected = get_selected_labels();
  if (selected.empty()) {
    return { };
  }
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return { };
  }
  auto const bounds = label_bounds(*this->scene, selected.front());
  auto const cw = std::max(1, metrics->get_char_width('M'));
  auto const ch = std::max(1, metrics->get_line_height());
  return { bounds.x * cw, bounds.y * ch };
}

std::shared_ptr<Viewport> GraphView::get_viewport() const {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto viewport = std::dynamic_pointer_cast<Viewport>(parent)) {
      return viewport;
    }
  }
  return { };
}

void GraphView::reveal_selection() {
  if (not this->scene or not this->has_selection()) {
    return;
  }
  auto const bounds = label_bounds(*this->scene, this->selection_caret);
  if (bounds.width <= 0 or bounds.height <= 0) {
    return;
  }
  if (auto viewport = get_viewport()) {
    viewport->scroll_rect_to_visible(bounds);
  }
}

void GraphView::init() {
  base::init();
  set_focusable(true);

  set_component_popup_menu(create_graph_popup_menu(std::static_pointer_cast<GraphView>(shared_from_this())));
}

void GraphView::add_notify() {
  if (auto ui = get_ui()) {
    ui->attach_to_window();
  }
  base::add_notify();
}

void GraphView::remove_notify() {
  this->hover = { };
  if (auto ui = get_ui()) {
    ui->detach_from_window();
    ui->unregister_drag_observer();
  }
  base::remove_notify();
}

std::shared_ptr<laf::GraphViewUI> GraphView::get_ui() const {
  return std::dynamic_pointer_cast<laf::GraphViewUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> GraphView::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
