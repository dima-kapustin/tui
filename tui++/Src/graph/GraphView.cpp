#include <tui++/graph/GraphView.h>

#include <tui++/Clipboard.h>
#include <tui++/graph/GraphPopupMenu.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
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

// The node an edge leads to when followed from `node`, or nullopt when the
// edge does not originate at `node` (or is untraversable in an undirected
// scene). Self-loops target the same node.
std::optional<std::size_t> edge_target_node(GraphScene const &scene, GraphSceneEdge const &edge,
                                            std::size_t node) {
  if (not edge.source_node or not edge.target_node) {
    return std::nullopt;
  }
  if (scene.directed) {
    if (*edge.source_node != node) {
      return std::nullopt;
    }
    return edge.target_node;
  }
  if (*edge.source_node == node) {
    return edge.target_node;
  }
  if (*edge.target_node == node) {
    return edge.source_node;
  }
  return std::nullopt;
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

// A Component does not receive MOUSE_DRAG itself: the window dispatcher
// retargets drags to the press target for screen listeners. GraphView
// registers this observer for the duration of one press.
class GraphViewDragObserver final: public EventListener<Event>, public std::enable_shared_from_this<GraphViewDragObserver> {
  std::weak_ptr<GraphView> view;

public:
  explicit GraphViewDragObserver(std::weak_ptr<GraphView> const &view) :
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

class GraphViewKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<GraphView> view;

public:
  explicit GraphViewKeyForwarder(std::weak_ptr<GraphView> const &view) :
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
  unregister_drag_observer();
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

void GraphView::on_mouse_pressed(MousePressEvent &e) {
  if (e.id != MousePressEvent::MOUSE_PRESSED) {
    return;
  }
  auto gx = 0, gy = 0;
  auto const has_point = grid_point(e.x, e.y, gx, gy);
  this->context_point = { e.x, e.y };
  this->context_point_set = true;
  this->context_target = has_point ? label_at(gx, gy) : LabelTarget { };
  if (e.is_popup_trigger) {
    return;
  }
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  request_focus(FocusEvent::Cause::ACTIVATION);
  if (not has_point or this->context_target.kind == LabelKind::NONE) {
    unregister_drag_observer();
    clear_selection();
    return;
  }
  auto const shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  if (shift and has_selection()) {
    set_selection(this->selection_anchor, this->context_target);
  } else {
    set_selection(this->context_target, this->context_target);
  }
  register_drag_observer();
  e.consume();
}

void GraphView::on_mouse_drag(int x, int y) {
  if (not this->drag_observer) {
    return;
  }
  auto gx = 0, gy = 0;
  if (not grid_point(x, y, gx, gy)) {
    return;
  }
  auto const target = label_at(gx, gy);
  if (target.kind == LabelKind::NONE) {
    return;
  }
  set_selection(this->selection_anchor, target);
}

void GraphView::on_mouse_release() {
  unregister_drag_observer();
}

void GraphView::on_key_pressed(KeyEvent &e) {
  auto const ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
  auto const code = e.get_key_code();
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
  if (not this->keyboard_navigation) {
    return;
  }
  if (e.modifiers & (InputEvent::ALT_DOWN | InputEvent::META_DOWN)) {
    return;
  }
  if (ctrl) {
    auto handled = true;
    switch (code) {
      case KeyEvent::VK_RIGHT:
        if (this->pending_edge.kind == LabelKind::EDGE) {
          follow_pending_edge();
        } else {
          enter_edge_choice();
        }
        break;
      case KeyEvent::VK_LEFT:
        set_pending_edge({ });
        break;
      case KeyEvent::VK_DOWN:
        cycle_pending_edge(1);
        break;
      case KeyEvent::VK_UP:
        cycle_pending_edge(-1);
        break;
      default:
        handled = false;
        break;
    }
    if (handled) {
      e.consume();
    }
    return;
  }
  auto const shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto handled = false;
  switch (code) {
    case KeyEvent::VK_LEFT:
      handled = navigate_node(GraphDirection::LEFT, shift);
      break;
    case KeyEvent::VK_RIGHT:
      handled = navigate_node(GraphDirection::RIGHT, shift);
      break;
    case KeyEvent::VK_UP:
      handled = navigate_node(GraphDirection::UP, shift);
      break;
    case KeyEvent::VK_DOWN:
      handled = navigate_node(GraphDirection::DOWN, shift);
      break;
    case KeyEvent::VK_HOME:
      handled = select_boundary_node(false);
      break;
    case KeyEvent::VK_END:
      handled = select_boundary_node(true);
      break;
    default:
      break;
  }
  if (handled) {
    e.consume();
  }
}

std::optional<std::size_t> GraphView::current_selected_node() const {
  if (not this->scene) {
    return std::nullopt;
  }
  auto const valid_node = [this](LabelTarget target) {
    return target.kind == LabelKind::NODE and target.index < this->scene->nodes.size() and
           not this->scene->nodes[target.index].label.empty();
  };
  if (valid_node(this->selection_caret)) {
    return this->selection_caret.index;
  }
  if (valid_node(this->selection_anchor)) {
    return this->selection_anchor.index;
  }
  return std::nullopt;
}

std::vector<std::size_t> GraphView::outgoing_edges(GraphScene const &scene, std::size_t node) const {
  auto result = std::vector<std::size_t> { };
  for (auto i = std::size_t { 0 }; i < scene.edges.size(); ++i) {
    if (edge_target_node(scene, scene.edges[i], node)) {
      result.push_back(i);
    }
  }
  return result;
}

bool GraphView::navigate_node(GraphDirection direction, bool extend) {
  if (not this->scene) {
    return false;
  }
  auto boxes = std::vector<Rectangle> { };
  auto nodes = std::vector<std::size_t> { };
  for (auto i = std::size_t { 0 }; i < this->scene->nodes.size(); ++i) {
    auto const &node = this->scene->nodes[i];
    if (node.label.empty()) {
      continue;
    }
    boxes.push_back(node.bounds);
    nodes.push_back(i);
  }
  if (boxes.empty()) {
    return false;
  }
  auto current = std::optional<std::size_t> { };
  if (auto selected = current_selected_node()) {
    for (auto i = std::size_t { 0 }; i < nodes.size(); ++i) {
      if (nodes[i] == *selected) {
        current = i;
        break;
      }
    }
  }
  auto next = std::optional<std::size_t> { };
  if (not current) {
    auto const reverse = direction == GraphDirection::UP or direction == GraphDirection::LEFT;
    next = first_box_in_reading_order(boxes, reverse);
  } else {
    next = nearest_box_in_direction(boxes, *current, direction);
  }
  if (next) {
    select(LabelTarget { LabelKind::NODE, nodes[*next] }, extend);
    reveal_selection();
  } else if (this->pending_edge.kind != LabelKind::NONE) {
    set_pending_edge({ });
  }
  return true;
}

bool GraphView::select_boundary_node(bool last) {
  if (not this->scene) {
    return false;
  }
  auto boxes = std::vector<Rectangle> { };
  auto nodes = std::vector<std::size_t> { };
  for (auto i = std::size_t { 0 }; i < this->scene->nodes.size(); ++i) {
    auto const &node = this->scene->nodes[i];
    if (node.label.empty()) {
      continue;
    }
    boxes.push_back(node.bounds);
    nodes.push_back(i);
  }
  if (boxes.empty()) {
    return false;
  }
  if (auto next = first_box_in_reading_order(boxes, last)) {
    select(LabelTarget { LabelKind::NODE, nodes[*next] }, false);
    reveal_selection();
  }
  return true;
}

bool GraphView::enter_edge_choice() {
  if (not this->scene) {
    return false;
  }
  auto const node = current_selected_node();
  if (not node) {
    return false;
  }
  auto const edges = outgoing_edges(*this->scene, *node);
  if (edges.empty()) {
    return false;
  }
  set_pending_edge(LabelTarget { LabelKind::EDGE, edges.front() });
  return true;
}

bool GraphView::cycle_pending_edge(int delta) {
  if (not this->scene) {
    return false;
  }
  auto const node = current_selected_node();
  if (not node) {
    return false;
  }
  auto const edges = outgoing_edges(*this->scene, *node);
  if (edges.empty()) {
    return false;
  }
  auto position = std::optional<std::size_t> { };
  if (this->pending_edge.kind == LabelKind::EDGE) {
    for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
      if (edges[i] == this->pending_edge.index) {
        position = i;
        break;
      }
    }
  }
  std::size_t next = 0;
  if (position) {
    auto const count = static_cast<long long>(edges.size());
    auto const step = static_cast<long long>(*position) + delta;
    next = std::size_t((step % count + count) % count);
  } else {
    next = delta < 0 ? edges.size() - 1 : 0;
  }
  set_pending_edge(LabelTarget { LabelKind::EDGE, edges[next] });
  return true;
}

bool GraphView::follow_pending_edge() {
  if (not this->scene or this->pending_edge.kind != LabelKind::EDGE or
      this->pending_edge.index >= this->scene->edges.size()) {
    return false;
  }
  auto const node = current_selected_node();
  if (not node) {
    return false;
  }
  auto const target = edge_target_node(*this->scene, this->scene->edges[this->pending_edge.index], *node);
  if (not target or *target >= this->scene->nodes.size() or this->scene->nodes[*target].label.empty()) {
    return false;
  }
  select(LabelTarget { LabelKind::NODE, *target }, false);
  reveal_selection();
  return true;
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

void GraphView::on_key_typed(KeyEvent &e) {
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

void GraphView::register_drag_observer() {
  if (not this->drag_observer) {
    this->drag_observer = std::make_shared<GraphViewDragObserver>(std::static_pointer_cast<GraphView>(shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void GraphView::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void GraphView::init() {
  base::init();
  set_focusable(true);

  add_listener([this](MouseMoveEvent &e) {
    if (this->scene) {
      set_hover_target(hit_test(e.x, e.y));
    }
  });
  add_listener({ MouseOverEvent::MOUSE_ENTERED, MouseOverEvent::MOUSE_EXITED }, [this](MouseOverEvent &e) {
    if (e.type() == MouseOverEvent::MOUSE_EXITED) {
      set_hover_target({ });
    }
  });
  add_listener(MousePressEvent::MOUSE_PRESSED, [this](MousePressEvent &e) {
    on_mouse_pressed(e);
  });
  add_listener(MousePressEvent::MOUSE_RELEASED, [this](MousePressEvent &) {
    on_mouse_release();
  });

  set_component_popup_menu(create_graph_popup_menu(std::static_pointer_cast<GraphView>(shared_from_this())));
}

void GraphView::add_notify() {
  base::add_notify();
  if (auto window = get_containing_window()) {
    this->key_forwarder = std::make_shared<GraphViewKeyForwarder>(std::static_pointer_cast<GraphView>(shared_from_this()));
    window->add_listener(this->key_forwarder);
  }
}

void GraphView::remove_notify() {
  unregister_drag_observer();
  this->hover = { };
  if (auto window = get_containing_window(); window and this->key_forwarder) {
    window->remove_listener(this->key_forwarder);
  }
  this->key_forwarder.reset();
  base::remove_notify();
}

std::shared_ptr<laf::GraphViewUI> GraphView::get_ui() const {
  return std::dynamic_pointer_cast<laf::GraphViewUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> GraphView::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
