#pragma once

#include <tui++/Table.h>
#include <tui++/tree/TreeRows.h>

#include <tui++/tree/TreeNode.h>

#include <cstddef>
#include <memory>
#include <unordered_set>
#include <vector>

namespace tui {

class TreeTableModel;

// A tree whose nodes occupy the first visible column of a Table. Expansion is
// the view's state, as in Tree; the visible rows are flattened with the same
// helper, and the remaining columns come from the TreeTableModel. The table's
// header, selection, scrolling, editor and look-and-feel are inherited.
class TreeTable: public Table {
  using base = Table;

public:
  ~TreeTable() override;

  // TreeTable's data path. Table's own TableModel (get_model/set_model) stays
  // empty and unused here; the cell accessors below read the tree model.
  void set_tree_table_model(std::shared_ptr<TreeTableModel> model);
  std::shared_ptr<TreeTableModel> get_tree_table_model() const;

  // The cell accessors map visible rows to nodes and columns to the model; the
  // value reference and text view are call-scoped like Table's.
  size_t get_row_count() const override;
  CellValue const &get_value_at(size_t row, size_t column) const override;
  std::string_view get_text_at(size_t row, size_t column, CellValue const &value) const override;
  bool is_cell_editable(size_t row, size_t column) const override;
  CellValue value_from_text(size_t row, size_t column, std::string_view text) const override;
  void value_changed(size_t row, size_t column, CellValue value) override;

  int get_cell_text_x(size_t row, size_t column) const override;

  // Sorting visible rows would flatten the hierarchy; TreeTable's header
  // focuses and reorders columns but does not sort.
  bool is_sortable() const override;

  // The displayed column that holds the tree. It moves with the header's
  // reorder gesture.
  size_t get_tree_column() const;
  void set_tree_column(size_t column);

  size_t get_row_depth(size_t row) const;
  std::shared_ptr<TreeNode> get_node_at_row(size_t row) const;
  int get_row_for_node(std::shared_ptr<TreeNode> const &node) const;

  // Whether the model's root paints as a row. A hidden root's children are
  // the top-level rows; the root itself stays expanded and a selection on it
  // is cleared, because it has no row to show it on.
  void set_root_visible(bool visible);
  bool is_root_visible() const {
    return this->root_visible;
  }

  bool is_expanded(std::shared_ptr<TreeNode> const &node) const;
  void set_expanded(std::shared_ptr<TreeNode> const &node, bool expanded);
  void expand_row(size_t row);
  void collapse_row(size_t row);

  // Makes the node's row the anchor of a block over its visible subtree in
  // `column`.
  //   - The block covers the node and every displayed descendant below it.
  //   - It follows expansion and drops out while an ancestor hides the node.
  //   - A leaf or a collapsed node covers one row, which paints no merged
  //     block.
  void set_subtree_span(std::shared_ptr<TreeNode> const &node, size_t column,
                        HorizontalAlignment horizontal = HorizontalAlignment::LEFT,
                        VerticalAlignment vertical = VerticalAlignment::TOP);
  // Removes every subtree block.
  void clear_subtree_spans();

  int get_indent() const;
  int get_text_x(size_t depth) const;
  Rectangle get_handle_bounds(size_t row) const;

  std::string to_string() const override;

protected:
  TreeTable();

  void init() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

  // Tree gestures apply while the selected cell is in the tree column; every
  // other key keeps the table's behavior.
  void on_key_pressed(KeyEvent &e) override;
  void on_mouse_pressed(MousePressEvent &e) override;
  void on_mouse_clicked(MouseClickEvent &e) override;
  void model_changed(ChangeEvent &e) override;
  void column_moved(size_t from, size_t to) override;
  void column_inserted(size_t index) override;
  void column_removed(size_t index) override;
  std::optional<size_t> get_column_change_model_row(size_t row) const override;
  void select_column_change_model_row(size_t model_row, size_t column) override;

private:
  struct SubtreeSpan {
    std::weak_ptr<TreeNode> node;
    size_t column = 0;
    HorizontalAlignment horizontal = HorizontalAlignment::LEFT;
    VerticalAlignment vertical = VerticalAlignment::TOP;
  };

  std::shared_ptr<TreeTableModel> tree_table_model;
  std::vector<TreeRow> rows;
  std::unordered_set<TreeNode const *> expanded_nodes;
  std::vector<SubtreeSpan> subtree_spans;
  size_t tree_column = 0;
  bool root_visible = true;

  size_t get_declared_span_count() const override;
  TableSpan get_declared_span_at(size_t index) const override;
  // The displayed rows from `row` down to the last descendant below it.
  size_t get_visible_subtree_rows(size_t row) const;

  ChangeListener tree_model_listener = std::bind(&TreeTable::model_changed, this, std::placeholders::_1);

  void rebuild_rows();
  // After rows were rebuilt: follow the edited node to its new row and remap
  // the selection by node identity, or land on `fallback_row` when the
  // selected node is gone (a collapsed branch).
  void sync_rows(std::shared_ptr<TreeNode> const &selected_node, size_t selected_column, std::optional<TableCell> edited, std::shared_ptr<TreeNode> const &edited_node, int fallback_row);
  void toggle_row(size_t row);
  bool handle_hit(int x, int y, size_t row) const;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);
};

}
