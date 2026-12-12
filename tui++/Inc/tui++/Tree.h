#pragma once

#include <tui++/tree/TreeCellRenderer.h>

#include <tui++/Component.h>
#include <tui++/Scrollable.h>
#include <tui++/tree/TreeModel.h>
#include <tui++/tree/TreeRows.h>
#include <tui++/tree/TreeSelectionModel.h>
#include <tui++/tree/TreeNode.h>

#include <tui++/event/TreeExpansionEvent.h>

#include <functional>
#include <memory>
#include <unordered_set>
#include <vector>

namespace tui {

class Viewport;
class TreeKeyForwarder;
class TreeCellEditor;

// The visible rows of a TreeModel in preorder. A node's
// children follow it only while the node is expanded; expansion is the
// view's state, not the model's. The rows are flattened into a vector, so a
// row lookup is an index rather than a walk, and every mutation that can
// change the flattening (a model change, an expansion change) rebuilds it.
class Tree: public ComponentExtension<Component, TreeExpansionEvent>, public Scrollable {
  using base = ComponentExtension<Component, TreeExpansionEvent>;

public:
  ~Tree() override;

  // A null model becomes an empty DefaultTreeModel. A new model resets the
  // expansion state, expands its root and clears the selection.
  void set_model(std::shared_ptr<TreeModel> model);
  std::shared_ptr<TreeModel> get_model() const;

  // Whether the model's root paints as a row. A hidden root's children are
  // the top-level rows; the root itself stays expanded and its selection is
  // cleared, because it has no row to show it on.
  void set_root_visible(bool visible);
  bool is_root_visible() const {
    return this->root_visible;
  }

  // The value one node shows: empty for a null node, else the model's value.
  // The reference points into the model's storage; a model change invalidates
  // it.
  CellValue const &get_value(std::shared_ptr<TreeNode> const &node) const;
  // The text one node shows: empty for a null node, else the model's text.
  // `value` is the node's value; the view is valid until the next text fetch.
  std::string_view get_text(std::shared_ptr<TreeNode> const &node, CellValue const &value) const;

  void set_selection_model(std::shared_ptr<TreeSelectionModel> model);
  std::shared_ptr<TreeSelectionModel> get_selection_model() const;

  void set_cell_renderer(std::shared_ptr<TreeCellRenderer> renderer);
  std::shared_ptr<TreeCellRenderer> get_cell_renderer() const;

  // Wraps each row's text into the tree's width and grows the row to the
  // wrapped line count. Off by default: a row is one base line.
  void set_line_wrap(bool wrap);
  bool is_line_wrap() const;

  // The in-place editor; null installs a new default editor. Replacing an
  // editor ends the edit in flight without committing it.
  void set_cell_editor(std::shared_ptr<TreeCellEditor> editor);
  std::shared_ptr<TreeCellEditor> get_cell_editor() const;

  // Starts editing the selected node, or `node`. A null node, a hidden node
  // and a node outside the model are rejected. F2 is the keyboard gesture.
  void start_editing();
  void start_editing(std::shared_ptr<TreeNode> const &node);
  void stop_editing(bool commit);
  bool is_editing() const;

  // The flattened row list: the visible rows in preorder.
  size_t get_row_count() const;
  std::shared_ptr<TreeNode> get_node_for_row(size_t row) const;
  size_t get_row_depth(size_t row) const;
  int get_row_for_node(std::shared_ptr<TreeNode> const &node) const;
  int get_row_at(int y) const;

  Rectangle get_row_bounds(size_t row) const;
  Rectangle get_handle_bounds(size_t row) const;

  bool is_expanded(std::shared_ptr<TreeNode> const &node) const;
  void set_expanded(std::shared_ptr<TreeNode> const &node, bool expanded);
  void expand_row(size_t row);
  void collapse_row(size_t row);

  // The base line height and one row's height at the current layout.
  int get_row_height() const;
  int get_row_height(size_t row) const;
  // The row's top in the tree's coordinates; the first row starts at zero.
  int get_row_y(size_t row) const;
  int get_cell_width() const;
  int get_indent() const;
  int get_text_x(size_t depth) const;
  // The content width a renderer paints a row's text into, in screen units.
  int get_cell_text_width(size_t row) const;

  void select_row(size_t row);
  void scroll_row_to_visible(size_t row);

  int get_visible_row_count() const;
  void set_visible_row_count(int count);

  // Scrollable -----------------------------------------------------------

  Dimension get_preferred_scrollable_viewport_size() const override;
  int get_scrollable_unit_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  int get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  bool get_scrollable_tracks_viewport_width() const override;
  bool get_scrollable_tracks_viewport_width(int available_width) const override;
  bool get_scrollable_tracks_viewport_height() const override;

  std::string to_string() const override;

protected:
  Tree();

  void init() override;
  void update_ui() override;
  void do_layout() override;
  void add_notify() override;
  void remove_notify() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  std::shared_ptr<TreeModel> model;
  std::shared_ptr<TreeSelectionModel> selection_model;
  std::shared_ptr<TreeCellRenderer> cell_renderer;
  std::shared_ptr<TreeCellEditor> cell_editor;
  std::vector<TreeRow> rows;
  mutable std::string text_scratch;
  std::unordered_set<TreeNode const *> expanded_nodes;
  bool root_visible = true;
  int visible_row_count = 20;

  // The effective layout: per-row heights and the row prefix sums (index 0 is
  // the first row's top). Rebuilt by refresh_content_size.
  std::vector<int> row_heights;
  std::vector<int> row_offsets { 0 };
  // The content width the row heights were measured at. A wrapped tree
  // remeasures when its assigned width differs.
  int content_width = 0;
  bool line_wrap = false;

  ChangeListener model_listener = std::bind(&Tree::model_changed, this, std::placeholders::_1);
  std::function<void(TreeSelectionEvent &)> selection_listener = std::bind(&Tree::selection_changed, this, std::placeholders::_1);

  std::shared_ptr<TreeKeyForwarder> key_forwarder;

  void rebuild_rows();
  void refresh_content_size();
  void model_changed(ChangeEvent &e);
  void selection_changed(TreeSelectionEvent &e);
  void notify_scroll_pane();
  std::shared_ptr<Viewport> get_viewport() const;
  void on_key_pressed(KeyEvent &e);
  void on_mouse_pressed(MousePressEvent &e);
  void on_mouse_clicked(MouseClickEvent &e);
  void move_selection(int delta);
  void toggle_row(size_t row);
  bool handle_hit(int x, int y, size_t row) const;

  friend class TreeKeyForwarder;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);
};

}
