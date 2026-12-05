#include <tui++/Tree.h>

#include <tui++/tree/DefaultTreeModel.h>
#include <tui++/tree/TreeCellEditor.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TreeUI.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <algorithm>
#include <utility>

namespace tui {

// The framework dispatches key events to windows, not to the focus owner, so
// the tree registers a forwarder on its owning window while it is displayable.
// It stays in the tui namespace, not a nested one, so the friend declaration
// in the header names this class.
class TreeKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<Tree> tree;

public:
  explicit TreeKeyForwarder(std::weak_ptr<Tree> const &tree) :
      tree(tree) {
  }

  void key_pressed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto tree = this->tree.lock(); tree and KeyboardFocusManager::single->get_focus_owner() == tree) {
        tree->on_key_pressed(e);
      }
    }
  }

  void key_typed(KeyEvent &) override {
  }
};

Tree::Tree() :
    model(std::make_shared<DefaultTreeModel>()),
    selection_model(std::make_shared<TreeSelectionModel>()),
    cell_renderer(std::make_shared<TreeCellRenderer>()),
    cell_editor(std::make_shared<TreeCellEditor>()) {
}

Tree::~Tree() {
  this->model->remove_listener(this->model_listener);
  this->selection_model->remove_listener(this->selection_listener);
}

void Tree::init() {
  base::init();

  this->model->add_listener(this->model_listener);
  this->selection_model->add_listener(this->selection_listener);

  add_listener(MousePressEvent::MOUSE_PRESSED, [this](MousePressEvent &e) {
    on_mouse_pressed(e);
  });
  add_listener(MouseClickEvent::MOUSE_CLICKED, [this](MouseClickEvent &e) {
    on_mouse_clicked(e);
  });
  // The cell renderer paints the selection differently while the tree owns the
  // focus, so a focus change has to repaint the selected row.
  add_listener({ FocusEvent::FOCUS_GAINED, FocusEvent::FOCUS_LOST }, [this](FocusEvent &) {
    if (auto selected = this->selection_model->get_selected_node()) {
      if (auto row = get_row_for_node(selected); row >= 0) {
        repaint(get_row_bounds(size_t(row)));
      }
    }
  });

  rebuild_rows();
  refresh_content_size();
}

void Tree::update_ui() {
  base::update_ui();
  refresh_content_size();
  if (is_editing()) {
    this->cell_editor->update_bounds();
  }
  repaint();
}

void Tree::do_layout() {
  base::do_layout();
  if (is_editing()) {
    this->cell_editor->update_bounds();
  }
}

void Tree::add_notify() {
  if (auto window = get_containing_window()) {
    this->key_forwarder = std::make_shared<TreeKeyForwarder>(std::static_pointer_cast<Tree>(shared_from_this()));
    window->add_listener(this->key_forwarder);
  }
  base::add_notify();
}

void Tree::remove_notify() {
  if (auto window = get_containing_window(); window and this->key_forwarder) {
    window->remove_listener(this->key_forwarder);
  }
  this->key_forwarder.reset();
  base::remove_notify();
}

std::shared_ptr<laf::ComponentUI> Tree::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

// ---- model and selection ---------------------------------------------------

void Tree::set_model(std::shared_ptr<TreeModel> model) {
  stop_editing(false);
  this->model->remove_listener(this->model_listener);
  if (model) {
    this->model = std::move(model);
  } else {
    this->model = std::make_shared<DefaultTreeModel>();
  }
  this->model->add_listener(this->model_listener);

  this->expanded_nodes.clear();
  if (auto root = this->model->get_root(); root and not root->is_leaf()) {
    this->expanded_nodes.insert(root.get());
  }
  // Rebuild before clearing: a selection listener must observe the new rows,
  // not the rows of the model being replaced.
  rebuild_rows();
  this->selection_model->clear_selection();
  refresh_content_size();
  repaint();
}

std::shared_ptr<TreeModel> Tree::get_model() const {
  return this->model;
}

void Tree::set_selection_model(std::shared_ptr<TreeSelectionModel> model) {
  stop_editing(false);
  this->selection_model->remove_listener(this->selection_listener);
  if (model) {
    this->selection_model = std::move(model);
  } else {
    this->selection_model = std::make_shared<TreeSelectionModel>();
  }
  this->selection_model->add_listener(this->selection_listener);
  repaint();
}

std::shared_ptr<TreeSelectionModel> Tree::get_selection_model() const {
  return this->selection_model;
}

void Tree::set_cell_renderer(std::shared_ptr<TreeCellRenderer> renderer) {
  if (renderer) {
    this->cell_renderer = std::move(renderer);
  } else {
    this->cell_renderer = std::make_shared<TreeCellRenderer>();
  }
  refresh_content_size();
  repaint();
}

std::shared_ptr<TreeCellRenderer> Tree::get_cell_renderer() const {
  return this->cell_renderer;
}

void Tree::set_cell_editor(std::shared_ptr<TreeCellEditor> editor) {
  if (this->cell_editor) {
    this->cell_editor->stop_editing(false);
  }
  this->cell_editor = editor ? std::move(editor) : std::make_shared<TreeCellEditor>();
}

std::shared_ptr<TreeCellEditor> Tree::get_cell_editor() const {
  return this->cell_editor;
}

void Tree::start_editing() {
  start_editing(this->selection_model->get_selected_node());
}

void Tree::start_editing(std::shared_ptr<TreeNode> const &node) {
  if (this->cell_editor) {
    this->cell_editor->start_editing(*this, node);
  }
}

void Tree::stop_editing(bool commit) {
  if (this->cell_editor) {
    this->cell_editor->stop_editing(commit);
  }
}

bool Tree::is_editing() const {
  return this->cell_editor and this->cell_editor->is_editing();
}

void Tree::model_changed(ChangeEvent &) {
  rebuild_rows();
  // A model change can remove or hide the row being edited; the field cannot
  // stay over a row the tree no longer paints. A row that moved keeps its
  // edit, but the field follows it.
  if (is_editing() and get_row_for_node(this->cell_editor->get_node()) < 0) {
    stop_editing(false);
  } else if (is_editing()) {
    this->cell_editor->update_bounds();
  }
  refresh_content_size();
  repaint();
}

void Tree::selection_changed(TreeSelectionEvent &e) {
  // A selection made while the editor is open (a program or a model change)
  // commits the row being left behind. A cleared selection means the edited
  // node left the model, so that path cancels instead of writing it back.
  if (is_editing() and this->cell_editor->get_node() != e.new_node) {
    stop_editing(e.new_node != nullptr);
  }
  auto old_row = get_row_for_node(e.old_node);
  auto new_row = get_row_for_node(e.new_node);
  if (old_row >= 0) {
    repaint(get_row_bounds(size_t(old_row)));
  }
  if (new_row >= 0) {
    repaint(get_row_bounds(size_t(new_row)));
    scroll_row_to_visible(size_t(new_row));
  }
}

// ---- rows ------------------------------------------------------------------

void Tree::rebuild_rows() {
  auto reachable = std::unordered_set<TreeNode const *> { };
  auto next_expanded = std::unordered_set<TreeNode const *> { };
  auto stack = std::vector<Row> { };
  if (auto root = this->model->get_root()) {
    stack.push_back( { root, 0 });
  }

  // Every node the model can reach, expanded or not: an expansion hidden under
  // a collapsed ancestor survives the rebuild, and only a node removed from
  // the model leaves the set.
  while (not stack.empty()) {
    auto entry = std::move(stack.back());
    stack.pop_back();
    // A custom TreeNode can report a cyclic parent/child relation; visiting a
    // node once keeps the walk finite (the default node rejects such inserts).
    if (not reachable.insert(entry.node.get()).second) {
      continue;
    }
    if (this->expanded_nodes.contains(entry.node.get())) {
      next_expanded.insert(entry.node.get());
    }
    for (auto index = entry.node->get_child_count(); index > 0; --index) {
      if (auto child = entry.node->get_child(index - 1)) {
        stack.push_back( { child, entry.depth + 1 });
      }
    }
  }
  this->expanded_nodes = std::move(next_expanded);

  auto next_rows = std::vector<Row> { };
  auto visited = std::unordered_set<TreeNode const *> { };
  if (auto root = this->model->get_root()) {
    stack.push_back( { root, 0 });
  }

  // Preorder with an explicit stack: a node's children go on in reverse so
  // the first child is popped first. Only an expanded node's children enter
  // the stack, so a collapsed subtree costs one row; the visited set keeps a
  // cyclic custom model finite.
  while (not stack.empty()) {
    auto entry = std::move(stack.back());
    stack.pop_back();
    if (not visited.insert(entry.node.get()).second) {
      continue;
    }
    next_rows.push_back( { entry.node, entry.depth });
    if (this->expanded_nodes.contains(entry.node.get())) {
      for (auto index = entry.node->get_child_count(); index > 0; --index) {
        if (auto child = entry.node->get_child(index - 1)) {
          stack.push_back( { child, entry.depth + 1 });
        }
      }
    }
  }
  this->rows = std::move(next_rows);

  // A selection may be hidden under a collapsed ancestor; it is cleared only
  // when the node is gone from the model.
  auto selected = this->selection_model->get_selected_node();
  if (selected and not reachable.contains(selected.get())) {
    this->selection_model->clear_selection();
  }
}

size_t Tree::get_row_count() const {
  return this->rows.size();
}

std::shared_ptr<TreeNode> Tree::get_node_for_row(size_t row) const {
  return row < this->rows.size() ? this->rows[row].node : nullptr;
}

size_t Tree::get_row_depth(size_t row) const {
  return row < this->rows.size() ? this->rows[row].depth : 0;
}

int Tree::get_row_for_node(std::shared_ptr<TreeNode> const &node) const {
  if (not node) {
    return -1;
  }
  for (auto row = size_t(0); row < this->rows.size(); ++row) {
    if (this->rows[row].node == node) {
      return int(row);
    }
  }
  return -1;
}

int Tree::get_row_at(int y) const {
  if (y < 0) {
    return -1;
  }
  auto row = y / get_row_height();
  return row < int(this->rows.size()) ? row : -1;
}

Rectangle Tree::get_row_bounds(size_t row) const {
  if (row >= this->rows.size()) {
    return { };
  }
  return { 0, int(row) * get_row_height(), get_width(), get_row_height() };
}

Rectangle Tree::get_handle_bounds(size_t row) const {
  if (row >= this->rows.size() or this->rows[row].node->is_leaf()) {
    return { };
  }
  return { int(this->rows[row].depth) * get_indent(), int(row) * get_row_height(), get_cell_width(), get_row_height() };
}

bool Tree::is_expanded(std::shared_ptr<TreeNode> const &node) const {
  return node and this->expanded_nodes.contains(node.get());
}

void Tree::set_expanded(std::shared_ptr<TreeNode> const &node, bool expanded) {
  if (not node or node->is_leaf() or is_expanded(node) == expanded) {
    return;
  }

  auto e = TreeExpansionEvent { std::static_pointer_cast<Tree>(shared_from_this()), node, //
      expanded ? TreeExpansionEvent::WILL_EXPAND : TreeExpansionEvent::WILL_COLLAPSE };
  fire_event(e);
  if (e.vetoed) {
    return;
  }

  auto row = get_row_for_node(node);
  auto old_height = std::max(1, int(this->rows.size()) * get_row_height());

  if (expanded) {
    this->expanded_nodes.insert(node.get());
  } else {
    this->expanded_nodes.erase(node.get());
  }
  rebuild_rows();
  // A collapse can hide the row being edited; the field must not float over
  // whatever row took its place. An expansion can move a still-visible row,
  // so the field follows it.
  if (is_editing() and get_row_for_node(this->cell_editor->get_node()) < 0) {
    stop_editing(false);
  } else if (is_editing()) {
    this->cell_editor->update_bounds();
  }
  refresh_content_size();

  fire_event<TreeExpansionEvent>(std::static_pointer_cast<Tree>(shared_from_this()), node, //
      expanded ? TreeExpansionEvent::EXPANDED : TreeExpansionEvent::COLLAPSED);

  // A hidden node has no row to damage; its subtree enters the view when an
  // ancestor opens and that rebuild repaints the tail then.
  if (row < 0) {
    return;
  }
  // Only the rows from the toggled one down can have moved; the content above
  // it is untouched, so the damage stays in a tail band.
  auto y = row * get_row_height();
  auto new_height = std::max(1, int(this->rows.size()) * get_row_height());
  auto height = std::max(old_height, new_height) - y;
  if (height > 0) {
    repaint(0, y, get_width(), height);
  }
}

void Tree::expand_row(size_t row) {
  if (row < this->rows.size()) {
    set_expanded(this->rows[row].node, true);
  }
}

void Tree::collapse_row(size_t row) {
  if (row < this->rows.size()) {
    set_expanded(this->rows[row].node, false);
  }
}

int Tree::get_row_height() const {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_line_height());
  }
  return 1;
}

int Tree::get_cell_width() const {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_char_width('M'));
  }
  return 1;
}

int Tree::get_indent() const {
  return 2 * get_cell_width();
}

int Tree::get_text_x(size_t depth) const {
  return int(depth) * get_indent() + 2 * get_cell_width();
}

void Tree::refresh_content_size() {
  auto width = get_cell_width();
  for (auto const &row : this->rows) {
    width = std::max(width, get_text_x(row.depth) + this->cell_renderer->get_preferred_width(*this, *row.node));
  }
  auto height = std::max(1, int(this->rows.size()) * get_row_height());
  set_preferred_size(Dimension { width, height });
  // Grow the viewport's content size immediately so scroll range and clamps
  // are right without waiting for the next layout pass, then ask the pane
  // (when there is one) to re-run its bar-visibility decision.
  if (auto viewport = get_viewport()) {
    viewport->set_view_size(width, height);
  }
  notify_scroll_pane();
}

void Tree::select_row(size_t row) {
  if (row < this->rows.size()) {
    this->selection_model->set_selected_node(this->rows[row].node);
  }
}

void Tree::scroll_row_to_visible(size_t row) {
  if (row >= this->rows.size()) {
    return;
  }
  if (auto viewport = get_viewport()) {
    // Keep the viewport's current x and width: the row spans the viewport, so
    // revealing it scrolls vertically only and never to the content's edge.
    auto bounds = get_row_bounds(row);
    bounds.x = viewport->get_view_position().x;
    bounds.width = viewport->get_width();
    viewport->scroll_rect_to_visible(bounds);
  }
}

int Tree::get_visible_row_count() const {
  return this->visible_row_count;
}

void Tree::set_visible_row_count(int count) {
  count = std::max(0, count);
  if (count == this->visible_row_count) {
    return;
  }
  this->visible_row_count = count;
  // The pane's preferred height is the visible row count times the row height,
  // so both the pane and this component must re-run their layout.
  notify_scroll_pane();
  revalidate();
}

// ---- Scrollable ------------------------------------------------------------

Dimension Tree::get_preferred_scrollable_viewport_size() const {
  auto preferred = get_preferred_size();
  auto rows = std::max(1, std::min(int(this->rows.size()), this->visible_row_count));
  return { preferred.width, rows * get_row_height() };
}

int Tree::get_scrollable_unit_increment(Rectangle const &, Orientation orientation) const {
  return orientation == Orientation::VERTICAL ? get_row_height() : get_cell_width();
}

int Tree::get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const {
  auto extent = orientation == Orientation::VERTICAL ? visible_rect.height : visible_rect.width;
  return std::max(1, extent - get_scrollable_unit_increment(visible_rect, orientation));
}

bool Tree::get_scrollable_tracks_viewport_width() const {
  // Swing's JTree fills the viewport while its content fits; a wider content
  // keeps its natural width, so the pane grows a horizontal bar.
  if (auto viewport = get_viewport()) {
    return get_scrollable_tracks_viewport_width(viewport->get_width());
  }
  return false;
}

bool Tree::get_scrollable_tracks_viewport_width(int available_width) const {
  // The layout pass's width, not the viewport's current (still zero on the
  // first pass) width: the tree fills the viewport from its first paint.
  return get_preferred_size().width <= available_width;
}

bool Tree::get_scrollable_tracks_viewport_height() const {
  return false;
}

std::string Tree::to_string() const {
  return describe("tree");
}

// ---- keyboard --------------------------------------------------------------

void Tree::move_selection(int delta) {
  if (this->rows.empty()) {
    return;
  }
  auto selected = this->selection_model->get_selected_node();
  auto row = selected ? get_row_for_node(selected) : -1;
  auto target = row < 0 ? (delta > 0 ? 0 : int(this->rows.size()) - 1) : std::clamp(row + delta, 0, int(this->rows.size()) - 1);
  select_row(size_t(target));
}

void Tree::toggle_row(size_t row) {
  if (row >= this->rows.size()) {
    return;
  }
  auto node = this->rows[row].node;
  if (not node->is_leaf()) {
    set_expanded(node, not is_expanded(node));
  }
}

void Tree::on_key_pressed(KeyEvent &e) {
  auto page = std::max(1, this->visible_row_count - 1);
  if (auto viewport = get_viewport()) {
    page = std::max(1, viewport->get_height() / get_row_height() - 1);
  }

  switch (e.get_key_code()) {
  case KeyEvent::VK_UP:
    move_selection(-1);
    e.consume();
    return;
  case KeyEvent::VK_DOWN:
    move_selection(1);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_UP:
    move_selection(-page);
    e.consume();
    return;
  case KeyEvent::VK_PAGE_DOWN:
    move_selection(page);
    e.consume();
    return;
  case KeyEvent::VK_HOME:
    if (not this->rows.empty()) {
      select_row(0);
    }
    e.consume();
    return;
  case KeyEvent::VK_END:
    if (not this->rows.empty()) {
      select_row(this->rows.size() - 1);
    }
    e.consume();
    return;
  case KeyEvent::VK_RIGHT: {
    auto node = this->selection_model->get_selected_node();
    if (node and not node->is_leaf()) {
      if (not is_expanded(node)) {
        set_expanded(node, true);
      } else {
        auto row = get_row_for_node(node);
        if (row >= 0 and row + 1 < int(this->rows.size())) {
          select_row(size_t(row + 1)); // the first child follows an expanded node
        }
      }
    }
    e.consume();
    return;
  }
  case KeyEvent::VK_LEFT: {
    auto node = this->selection_model->get_selected_node();
    if (node) {
      if (is_expanded(node)) {
        set_expanded(node, false);
      } else if (auto parent = node->get_parent()) {
        auto row = get_row_for_node(parent);
        if (row >= 0) {
          select_row(size_t(row));
        }
      }
    }
    e.consume();
    return;
  }
  case KeyEvent::VK_F2:
    start_editing();
    e.consume();
    return;
  case KeyEvent::VK_ENTER: {
    auto node = this->selection_model->get_selected_node();
    if (node) {
      auto row = get_row_for_node(node);
      if (row >= 0) {
        toggle_row(size_t(row));
      }
    }
    e.consume();
    return;
  }
  default:
    return;
  }
}

// ---- mouse -----------------------------------------------------------------

void Tree::on_mouse_pressed(MousePressEvent &e) {
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  // A press on another row (or on the handle next to the field) commits the
  // row being edited before the press selects its own.
  if (is_editing()) {
    stop_editing(true);
  }
  request_focus(false, true, FocusEvent::Cause::MOUSE_EVENT);
  auto row = get_row_at(e.y);
  if (row >= 0) {
    select_row(size_t(row));
    if (handle_hit(e.x, e.y, size_t(row))) {
      toggle_row(size_t(row));
    }
    e.consume();
  }
}

void Tree::on_mouse_clicked(MouseClickEvent &e) {
  if (e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  if (e.click_count >= 2) {
    auto row = get_row_at(e.y);
    if (row >= 0) {
      toggle_row(size_t(row));
      e.consume();
    }
  }
}

bool Tree::handle_hit(int x, int y, size_t row) const {
  return get_handle_bounds(row).contains(x, y);
}

// ---- layout ----------------------------------------------------------------

std::shared_ptr<Viewport> Tree::get_viewport() const {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto viewport = std::dynamic_pointer_cast<Viewport>(parent)) {
      return viewport;
    }
  }
  return { };
}

void Tree::notify_scroll_pane() {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
      pane->revalidate();
      return;
    }
  }
}

}
