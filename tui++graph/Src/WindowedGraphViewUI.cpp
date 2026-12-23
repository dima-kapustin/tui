#include <tui++/graph/WindowedGraphViewUI.h>

#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/graph/GraphView.h>
#include <tui++/graph/WindowedGraphView.h>

#include <algorithm>

namespace tui::laf {

namespace {

constexpr int PAN_STEP = 4;

}

// The framework dispatches keys to windows, not to the focus owner, so the
// view forwards the keys of its window while the owned GraphView holds the
// focus.
class WindowedGraphViewUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<tui::graph::WindowedGraphView> view;

public:
  explicit KeyForwarder(std::weak_ptr<tui::graph::WindowedGraphView> const &view) :
      view(view) {
  }

  void key_pressed(KeyEvent &e) override {
    auto view = this->view.lock();
    if (view) {
      if (auto ui = view->get_ui()) {
        ui->key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

WindowedGraphViewUI::~WindowedGraphViewUI() {
  detach_from_window();
}

void WindowedGraphViewUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  this->view = static_cast<tui::graph::WindowedGraphView *>(c.get());
  this->mouse_wheel_listener = forward_to_ui<WindowedGraphViewUI>(std::weak_ptr<Component> { c }, &WindowedGraphViewUI::mouse_wheeled);
  c->add_listener(this->mouse_wheel_listener);
  attach_to_window();
}

void WindowedGraphViewUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  detach_from_window();
  if (this->view) {
    this->view->remove_listener(this->mouse_wheel_listener);
  }
  this->view = nullptr;
  this->mouse_wheel_listener = { };
  ComponentUI::uninstall_ui(c);
}

void WindowedGraphViewUI::attach_to_window() {
  if (not this->view) {
    return;
  }
  auto window = this->view->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<tui::graph::WindowedGraphView> { std::static_pointer_cast<tui::graph::WindowedGraphView>(this->view->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void WindowedGraphViewUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void WindowedGraphViewUI::mouse_wheeled(MouseWheelEvent &e) {
  if (not this->view or e.wheel_rotation == 0) {
    return;
  }
  auto const amount = e.wheel_rotation < 0 ? -3 : 3;
  if ((e.modifiers & InputEvent::SHIFT_DOWN) != 0) {
    this->view->pan_by(amount, 0);
  } else {
    this->view->pan_by(0, amount);
  }
  e.consume();
}

void WindowedGraphViewUI::key_pressed(KeyEvent &e) {
  if (e.id != KeyEvent::KEY_PRESSED or e.consumed or not this->view) {
    return;
  }
  auto &target = *this->view;
  auto const child = target.get_view();
  if (not child or not child->is_focus_owner()) {
    return;
  }
  auto const ctrl = (e.modifiers & InputEvent::CTRL_DOWN) != 0;
  auto const alt = (e.modifiers & (InputEvent::ALT_DOWN | InputEvent::META_DOWN)) != 0;
  auto const shift = (e.modifiers & InputEvent::SHIFT_DOWN) != 0;
  auto const code = e.get_key_code();
  if (alt) {
    switch (code) {
      case KeyEvent::VK_LEFT:
        target.pan_by(-PAN_STEP, 0);
        break;
      case KeyEvent::VK_RIGHT:
        target.pan_by(PAN_STEP, 0);
        break;
      case KeyEvent::VK_UP:
        target.pan_by(0, -PAN_STEP);
        break;
      case KeyEvent::VK_DOWN:
        target.pan_by(0, PAN_STEP);
        break;
      default:
        return;
    }
    e.consume();
    return;
  }
  if (ctrl) {
    switch (code) {
      case KeyEvent::VK_RIGHT:
        if (target.get_pending_edge()) {
          follow_pending_edge();
        } else {
          enter_edge_choice();
        }
        break;
      case KeyEvent::VK_LEFT:
        target.set_pending_graph_edge(std::nullopt);
        break;
      case KeyEvent::VK_DOWN:
        cycle_pending_edge(1);
        break;
      case KeyEvent::VK_UP:
        cycle_pending_edge(-1);
        break;
      default:
        return;
    }
    e.consume();
    return;
  }
  auto handled = false;
  switch (code) {
    case KeyEvent::VK_LEFT:
      handled = move_selection(GraphDirection::LEFT, shift);
      break;
    case KeyEvent::VK_RIGHT:
      handled = move_selection(GraphDirection::RIGHT, shift);
      break;
    case KeyEvent::VK_UP:
      handled = move_selection(GraphDirection::UP, shift);
      break;
    case KeyEvent::VK_DOWN:
      handled = move_selection(GraphDirection::DOWN, shift);
      break;
    case KeyEvent::VK_HOME:
      handled = select_boundary_node(false);
      break;
    case KeyEvent::VK_END:
      handled = select_boundary_node(true);
      break;
    case KeyEvent::VK_PAGE_UP:
      target.pan_by(0, -std::max(1, target.get_viewport_size().height - 1));
      handled = true;
      break;
    case KeyEvent::VK_PAGE_DOWN:
      target.pan_by(0, std::max(1, target.get_viewport_size().height - 1));
      handled = true;
      break;
    default:
      return;
  }
  if (handled) {
    e.consume();
  }
}

std::optional<std::size_t> WindowedGraphViewUI::current_selected_node() const {
  if (not this->view) {
    return std::nullopt;
  }
  auto const child = this->view->get_view();
  if (not child) {
    return std::nullopt;
  }
  auto const caret = child->get_selection_caret();
  if (caret.kind == GraphView::LabelKind::NODE) {
    return this->view->graph_node_at(caret.index);
  }
  return std::nullopt;
}

std::optional<std::size_t> WindowedGraphViewUI::edge_target(std::size_t graph_edge, std::size_t graph_node) const {
  if (not this->view) {
    return std::nullopt;
  }
  auto const &graph = this->view->get_graph();
  auto const &edges = graph.get_edges();
  if (graph_edge >= edges.size()) {
    return std::nullopt;
  }
  auto const &edge = edges[graph_edge];
  auto const count = graph.get_nodes().size();
  if (edge.from >= count or edge.to >= count) {
    return std::nullopt;
  }
  if (graph.is_directed()) {
    if (edge.from != graph_node) {
      return std::nullopt;
    }
    return edge.to;
  }
  if (edge.from == graph_node) {
    return edge.to;
  }
  if (edge.to == graph_node) {
    return edge.from;
  }
  return std::nullopt;
}

std::vector<std::size_t> WindowedGraphViewUI::outgoing_edges(std::size_t graph_node) const {
  auto result = std::vector<std::size_t> { };
  if (not this->view) {
    return result;
  }
  auto const &edges = this->view->get_graph().get_edges();
  for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
    if (edge_target(i, graph_node)) {
      result.push_back(i);
    }
  }
  return result;
}

bool WindowedGraphViewUI::enter_edge_choice() {
  if (not this->view) {
    return false;
  }
  auto const node = current_selected_node();
  if (not node) {
    return false;
  }
  auto const edges = outgoing_edges(*node);
  if (edges.empty()) {
    return false;
  }
  this->view->set_pending_graph_edge(edges.front());
  return true;
}

bool WindowedGraphViewUI::cycle_pending_edge(int delta) {
  if (not this->view) {
    return false;
  }
  auto const node = current_selected_node();
  if (not node) {
    return false;
  }
  auto const edges = outgoing_edges(*node);
  if (edges.empty()) {
    return false;
  }
  auto const pending = this->view->get_pending_edge();
  auto position = std::optional<std::size_t> { };
  if (pending) {
    for (auto i = std::size_t { 0 }; i < edges.size(); ++i) {
      if (edges[i] == *pending) {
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
  this->view->set_pending_graph_edge(edges[next]);
  return true;
}

bool WindowedGraphViewUI::follow_pending_edge() {
  if (not this->view) {
    return false;
  }
  auto const pending = this->view->get_pending_edge();
  if (not pending) {
    return false;
  }
  auto const node = current_selected_node();
  if (not node) {
    return false;
  }
  auto const target = edge_target(*pending, *node);
  if (not target) {
    return false;
  }
  auto const selected = this->view->reveal_and_select_node(*target, false);
  if (selected and this->view->get_pending_edge()) {
    this->view->set_pending_graph_edge(std::nullopt);
  }
  return selected;
}

void WindowedGraphViewUI::collect_selectable_nodes(std::vector<Rectangle> &boxes, std::vector<std::size_t> &nodes) const {
  boxes.clear();
  nodes.clear();
  if (not this->view) {
    return;
  }
  auto const &graph_nodes = this->view->get_graph().get_nodes();
  auto const &placement = this->view->placement;
  auto const count = std::min(placement.nodes.size(), graph_nodes.size());
  for (auto i = std::size_t { 0 }; i < count; ++i) {
    auto const &node = graph_nodes[i];
    if (node.label.empty() and node.id.empty()) {
      continue;
    }
    boxes.push_back(placement.nodes[i]);
    nodes.push_back(i);
  }
}

bool WindowedGraphViewUI::move_selection(GraphDirection direction, bool extend) {
  if (not this->view) {
    return false;
  }
  auto boxes = std::vector<Rectangle> { };
  auto nodes = std::vector<std::size_t> { };
  this->collect_selectable_nodes(boxes, nodes);
  if (boxes.empty()) {
    return false;
  }
  auto current = std::optional<std::size_t> { };
  if (auto selected = this->current_selected_node()) {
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
    this->view->reveal_and_select_node(nodes[*next], extend);
    if (this->view->get_pending_edge()) {
      this->view->set_pending_graph_edge(std::nullopt);
    }
  } else if (this->view->get_pending_edge()) {
    this->view->set_pending_graph_edge(std::nullopt);
  }
  return true;
}

bool WindowedGraphViewUI::select_boundary_node(bool last) {
  if (not this->view) {
    return false;
  }
  auto boxes = std::vector<Rectangle> { };
  auto nodes = std::vector<std::size_t> { };
  this->collect_selectable_nodes(boxes, nodes);
  if (boxes.empty()) {
    return false;
  }
  if (auto next = first_box_in_reading_order(boxes, last)) {
    this->view->reveal_and_select_node(nodes[*next], false);
    if (this->view->get_pending_edge()) {
      this->view->set_pending_graph_edge(std::nullopt);
    }
  }
  return true;
}

}
