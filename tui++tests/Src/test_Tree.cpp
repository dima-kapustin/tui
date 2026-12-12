// Exercises the Tree view on the text screen: the flattened row list,
// expansion and selection, keyboard navigation, the mouse gestures, the
// Scrollable contract and the in-place editor. The LaF painting is covered by
// test_TreeUI.
#include <tui++/Button.h>
#include <tui++/Insets.h>
#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/DefaultTreeModel.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextField.h>
#include <tui++/Tree.h>
#include <tui++/tree/TreeCellEditor.h>
#include <tui++/tree/TreeSelectionModel.h>
#include <tui++/Viewport.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/TreeExpansionEvent.h>
#include <tui++/event/TreeSelectionEvent.h>
#include <tui++/terminal/Terminal.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

static CellValue const &value_of(TreeModel const &model, std::shared_ptr<TreeNode> const &node) {
  auto const *value = model.get_value(node);
  return value ? *value : empty_cell_value();
}

static void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

// A key stroke goes to the window, which forwards it to the focus owner.
static void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
}

// Mouse events are dispatched to the tree directly, in tree-local coordinates.
static void dispatch_press(std::shared_ptr<Tree> const &tree, int x, int y, MouseEvent::Button button = MouseEvent::LEFT_BUTTON) {
  auto event = MousePressEvent { tree, MousePressEvent::MOUSE_PRESSED, button, to_modifiers(button), x, y, false };
  tree->dispatch_event(event);
}

static void dispatch_click(std::shared_ptr<Tree> const &tree, int x, int y, unsigned click_count, MouseEvent::Button button = MouseEvent::LEFT_BUTTON) {
  auto event = MouseClickEvent { tree, button, to_modifiers(button), x, y, click_count, false };
  tree->dispatch_event(event);
}

// Records which rows the look-and-feel actually paints.
class RecordingTreeCellRenderer final: public TreeCellRenderer {
public:
  mutable std::vector<size_t> painted_rows;

  void paint_cell(Graphics &g, TreeCellContext const &context) const override {
    this->painted_rows.push_back(context.row);
    TreeCellRenderer::paint_cell(g, context);
  }
};

void test_Tree() {
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size( { 80, 24 });
  auto content = frame->get_content_pane();

  auto other = make_component<Button>("other");
  content->add(other);

  auto tree = make_component<Tree>();
  auto root = make_tree_node("root");
  auto a = make_tree_node("a");
  auto a1 = make_tree_node("a1");
  auto a1x = make_tree_node("a1x");
  auto a2 = make_tree_node("a2");
  auto b = make_tree_node("b");
  a->add(a1);
  a->add(a2);
  a1->add(a1x);
  root->add(a);
  root->add(b);

  auto model = std::make_shared<DefaultTreeModel>(root);
  tree->set_model(model);
  content->add(tree);

  frame->set_visible(true);
  drain();
  tree->set_bounds(0, 0, 40, 20);

  // ---- the flattened rows: preorder, children only while expanded ----
  CHECK(tree->get_model() == model);
  CHECK(tree->get_selection_model());
  CHECK(tree->get_cell_renderer());
  CHECK(tree->is_expanded(root));
  CHECK(not tree->is_expanded(a));
  CHECK(tree->get_row_count() == 3); // root, a, b: a's children are collapsed
  CHECK(tree->get_node_for_row(0) == root);
  CHECK(tree->get_node_for_row(1) == a);
  CHECK(tree->get_node_for_row(2) == b);
  CHECK(not tree->get_node_for_row(3));
  CHECK(tree->get_row_for_node(root) == 0);
  CHECK(tree->get_row_for_node(a) == 1);
  CHECK(tree->get_row_for_node(a1) == -1);
  auto orphan = make_tree_node("orphan");
  CHECK(tree->get_row_for_node(orphan) == -1);
  CHECK(tree->get_row_for_node(nullptr) == -1);

  // ---- geometry: row bands, the handle column and the text origin ----
  auto row_height = tree->get_row_height();
  auto cell_width = tree->get_cell_width();
  CHECK(row_height >= 1);
  CHECK(cell_width >= 1);
  CHECK(tree->get_indent() == 2 * cell_width);
  CHECK(tree->get_text_x(0) == 2 * cell_width);
  CHECK(tree->get_text_x(2) == 2 * tree->get_indent() + 2 * cell_width);
  CHECK(tree->get_row_bounds(0) == (Rectangle { 0, 0, tree->get_width(), row_height }));
  CHECK(tree->get_row_bounds(2).y == 2 * row_height);
  CHECK(tree->get_row_bounds(3) == Rectangle { });
  auto root_handle = tree->get_handle_bounds(0);
  CHECK(root_handle.x == 0);
  CHECK(root_handle.y == 0);
  CHECK(root_handle.width == cell_width);
  CHECK(root_handle.height == row_height);
  CHECK(tree->get_handle_bounds(1).x == tree->get_indent()); // a sits at depth 1
  CHECK(tree->get_handle_bounds(2) == Rectangle { });        // b is a leaf
  CHECK(tree->get_row_at(-1) == -1);
  CHECK(tree->get_row_at(2 * row_height) == 2);
  CHECK(tree->get_row_at(3 * row_height) == -1);

  // ---- selection events carry the old and the new node ----
  auto selection = tree->get_selection_model();
  auto selection_events = 0;
  std::shared_ptr<TreeNode> old_node;
  std::shared_ptr<TreeNode> new_node;
  selection->add_listener([&](TreeSelectionEvent &e) {
    ++selection_events;
    old_node = e.old_node;
    new_node = e.new_node;
  });

  tree->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(tree->is_focus_owner());

  // Down with no selection lands on the first row; Up on the last.
  dispatch_key(frame, KeyEvent::VK_DOWN);
  CHECK(selection->get_selected_node() == root);
  CHECK(selection_events == 1);
  CHECK(not old_node);
  CHECK(new_node == root);

  dispatch_key(frame, KeyEvent::VK_DOWN);
  CHECK(selection->get_selected_node() == a);
  CHECK(selection_events == 2);
  CHECK(old_node == root);
  CHECK(new_node == a);

  dispatch_key(frame, KeyEvent::VK_UP);
  CHECK(selection->get_selected_node() == root);
  dispatch_key(frame, KeyEvent::VK_END);
  CHECK(selection->get_selected_node() == b);
  dispatch_key(frame, KeyEvent::VK_HOME);
  CHECK(selection->get_selected_node() == root);

  // ---- page keys move by a page of visible rows ----
  tree->set_visible_row_count(3);
  tree->select_row(0);
  dispatch_key(frame, KeyEvent::VK_PAGE_DOWN);
  CHECK(selection->get_selected_node() == b); // row 2: one page down
  dispatch_key(frame, KeyEvent::VK_PAGE_UP);
  CHECK(selection->get_selected_node() == root);
  tree->set_visible_row_count(20);

  // ---- Right expands, then walks into the child; Left walks out and
  // collapses ----
  tree->select_row(0);
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(selection->get_selected_node() == a); // expanded root: first child
  CHECK(not tree->is_expanded(a));
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(tree->is_expanded(a)); // collapsed: expand, selection stays
  CHECK(selection->get_selected_node() == a);
  CHECK(tree->get_row_count() == 5);
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(selection->get_selected_node() == a1); // expanded: first child
  CHECK(tree->get_node_for_row(2) == a1);
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK(selection->get_selected_node() == a);
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK(not tree->is_expanded(a)); // expanded: collapse
  CHECK(tree->get_row_count() == 3);
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK(selection->get_selected_node() == root); // collapsed: the parent

  // ---- Enter toggles the selected row ----
  tree->select_row(1);
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(tree->is_expanded(a));
  CHECK(tree->get_row_count() == 5);
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not tree->is_expanded(a));
  CHECK(tree->get_row_count() == 3);

  // ---- expansion events: the vetoed WILL_* event blocks the change ----
  auto events = std::vector<TreeExpansionEvent::Id> { };
  auto veto = false;
  tree->add_listener([&](TreeExpansionEvent &e) {
    events.push_back(e.id);
    if (veto and e.id == TreeExpansionEvent::WILL_EXPAND) {
      e.vetoed = true;
    }
  });

  tree->set_expanded(a, true);
  CHECK(events.size() == 2);
  CHECK(events[0] == TreeExpansionEvent::WILL_EXPAND);
  CHECK(events[1] == TreeExpansionEvent::EXPANDED);
  CHECK(tree->is_expanded(a));
  CHECK(tree->get_row_count() == 5);
  CHECK(tree->get_preferred_size().height == 5 * row_height);

  events.clear();
  tree->set_expanded(a, false);
  CHECK(events.size() == 2);
  CHECK(events[0] == TreeExpansionEvent::WILL_COLLAPSE);
  CHECK(events[1] == TreeExpansionEvent::COLLAPSED);
  CHECK(not tree->is_expanded(a));
  CHECK(tree->get_row_count() == 3);
  CHECK(tree->get_preferred_size().height == 3 * row_height);

  events.clear();
  veto = true;
  tree->set_expanded(a, true);
  CHECK(events.size() == 1); // the WILL_EXPAND was vetoed
  CHECK(events[0] == TreeExpansionEvent::WILL_EXPAND);
  CHECK(not tree->is_expanded(a));
  CHECK(tree->get_row_count() == 3);

  veto = false;
  events.clear();
  tree->set_expanded(a, true);
  CHECK(tree->is_expanded(a));

  // A no-op and a leaf fire nothing.
  events.clear();
  tree->set_expanded(a, true);
  CHECK(events.empty());
  tree->set_expanded(b, true);
  CHECK(events.empty());

  // ---- expanding a hidden node keeps its state, fires paired events and
  // leaves the visible rows alone ----
  tree->set_expanded(a, false);
  CHECK(not tree->is_expanded(a1));
  events.clear();
  auto hidden_size = tree->get_preferred_size();
  auto hidden_rows = tree->get_row_count();
  tree->set_expanded(a1, true);
  CHECK(tree->is_expanded(a1));
  CHECK(events.size() == 2);
  CHECK(events[0] == TreeExpansionEvent::WILL_EXPAND);
  CHECK(events[1] == TreeExpansionEvent::EXPANDED);
  CHECK(tree->get_row_count() == hidden_rows);
  CHECK(tree->get_preferred_size() == hidden_size);

  events.clear();
  tree->set_expanded(a1, false);
  CHECK(not tree->is_expanded(a1));
  CHECK(events.size() == 2);
  CHECK(events[0] == TreeExpansionEvent::WILL_COLLAPSE);
  CHECK(events[1] == TreeExpansionEvent::COLLAPSED);
  CHECK(tree->get_row_count() == hidden_rows);

  events.clear();
  veto = true;
  tree->set_expanded(a1, true);
  CHECK(events.size() == 1);
  CHECK(events[0] == TreeExpansionEvent::WILL_EXPAND);
  CHECK(not tree->is_expanded(a1));
  veto = false;

  events.clear();
  tree->set_expanded(a1, true);
  CHECK(tree->is_expanded(a1));
  tree->set_expanded(a, true);
  CHECK(tree->is_expanded(a1));
  CHECK(tree->get_row_for_node(a1) >= 0);
  CHECK(tree->get_row_for_node(a1x) >= 0);
  CHECK(tree->get_row_count() == 6);

  // Restore the shape the later checks assume: a expanded, a1 collapsed.
  tree->set_expanded(a1, false);
  CHECK(tree->get_row_count() == 5);

  // ---- a hidden selection survives a collapse and returns unchanged ----
  tree->select_row(size_t(tree->get_row_for_node(a1)));
  auto selected_before_collapse = selection_events;
  CHECK(selection->get_selected_node() == a1);
  tree->set_expanded(a, false);
  CHECK(selection->get_selected_node() == a1);
  CHECK(tree->get_row_for_node(a1) == -1);
  CHECK(selection_events == selected_before_collapse);
  tree->set_expanded(a, true);
  CHECK(selection->get_selected_node() == a1);
  CHECK(tree->get_row_for_node(a1) >= 0);

  // ---- a model change rebuilds the visible rows under an expanded node ----
  auto a3 = make_tree_node("a3");
  a->add(a3);
  CHECK(tree->get_row_count() == 5); // the view has not heard about it yet
  model->node_changed(a);
  CHECK(tree->get_row_count() == 6);
  CHECK(tree->get_row_for_node(a3) == 4);
  CHECK(tree->get_node_for_row(5) == b);
  CHECK(tree->get_preferred_size().height == 6 * row_height);
  a->remove(a->get_child_count() - 1);
  model->node_changed(a);
  CHECK(tree->get_row_count() == 5);

  // ---- a press selects; a press on the handle toggles; a double click
  // toggles anywhere on the row ----
  auto a_row = tree->get_row_for_node(a);
  CHECK(a_row == 1);
  auto handle = tree->get_handle_bounds(size_t(a_row));
  CHECK(handle.width > 0);
  auto handle_y = handle.y + handle.height / 2;

  // ---- only the left button selects or toggles ----
  tree->select_row(0);
  auto expanded_rows = tree->get_row_count();
  dispatch_press(tree, handle.x, handle_y, MouseEvent::RIGHT_BUTTON);
  CHECK(selection->get_selected_node() == root);
  CHECK(tree->is_expanded(a));
  CHECK(tree->get_row_count() == expanded_rows);
  dispatch_press(tree, handle.x, handle_y, MouseEvent::MIDDLE_BUTTON);
  CHECK(selection->get_selected_node() == root);
  CHECK(tree->is_expanded(a));
  CHECK(tree->get_row_count() == expanded_rows);

  other->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(other->is_focus_owner());
  dispatch_press(tree, handle.x, handle_y);
  CHECK(tree->is_focus_owner());
  CHECK(selection->get_selected_node() == a);
  CHECK(not tree->is_expanded(a));
  CHECK(tree->get_row_count() == 3);

  tree->set_expanded(a, true);
  tree->select_row(4); // b
  dispatch_press(tree, tree->get_text_x(1), handle_y);
  CHECK(selection->get_selected_node() == a);
  CHECK(tree->is_expanded(a)); // the press was on the text, not the handle

  tree->select_row(0);
  auto b_row = tree->get_row_for_node(b);
  CHECK(b_row == 4);
  dispatch_press(tree, 0, tree->get_row_bounds(size_t(b_row)).y);
  CHECK(selection->get_selected_node() == b);
  CHECK(tree->is_expanded(a)); // b is a leaf: no handle, no toggle

  auto click_y = tree->get_row_bounds(size_t(a_row)).y;
  dispatch_click(tree, tree->get_text_x(1), click_y, 1);
  CHECK(tree->is_expanded(a)); // a single click is not a toggle
  dispatch_click(tree, tree->get_text_x(1), click_y, 2);
  CHECK(not tree->is_expanded(a));
  dispatch_click(tree, tree->get_text_x(1), click_y, 2);
  CHECK(tree->is_expanded(a));
  dispatch_click(tree, tree->get_text_x(1), click_y, 2, MouseEvent::RIGHT_BUTTON);
  CHECK(tree->is_expanded(a)); // a right double click does not toggle

  // ---- Scrollable: row units, a page of rows and the width contract ----
  auto visible = Rectangle { 0, 0, 10, 5 };
  auto unit_v = tree->get_scrollable_unit_increment(visible, Orientation::VERTICAL);
  auto unit_h = tree->get_scrollable_unit_increment(visible, Orientation::HORIZONTAL);
  CHECK(unit_v == row_height);
  CHECK(unit_h == cell_width);
  CHECK(tree->get_scrollable_block_increment(visible, Orientation::VERTICAL) == std::max(1, visible.height - unit_v));
  CHECK(tree->get_scrollable_block_increment(visible, Orientation::HORIZONTAL) == std::max(1, visible.width - unit_h));
  CHECK(not tree->get_scrollable_tracks_viewport_height());
  CHECK(tree->get_preferred_scrollable_viewport_size().width == tree->get_preferred_size().width);
  CHECK(tree->get_preferred_scrollable_viewport_size().height == 5 * row_height);
  CHECK(not tree->get_scrollable_tracks_viewport_width()); // no viewport

  // Inside a pane the tree fills the viewport while its content is narrower...
  auto pane = make_component<ScrollPane>();
  auto pane_tree = make_component<Tree>();
  auto pane_root = make_tree_node("root");
  pane_root->add(make_tree_node("x1"));
  auto pane_model = std::make_shared<DefaultTreeModel>(pane_root);
  pane_tree->set_model(pane_model);
  pane->set_viewport_view(pane_tree);
  pane->set_bounds(0, 0, 30, 10);
  pane->validate();
  CHECK(pane->get_viewport()->get_view() == pane_tree);
  CHECK(pane_tree->get_width() == pane->get_viewport()->get_width());
  CHECK(pane_tree->get_preferred_size().width < pane->get_viewport()->get_width());
  CHECK(pane_tree->get_scrollable_tracks_viewport_width());

  // ... and keeps its natural width, showing the horizontal bar, when the
  // content is wider.
  pane_root->set_value(std::string(60, 'x'));
  pane_model->node_changed(pane_root);
  pane->invalidate();
  pane->validate();
  CHECK(pane_tree->get_preferred_size().width > pane->get_viewport()->get_width());
  CHECK(not pane_tree->get_scrollable_tracks_viewport_width());
  CHECK(pane->horizontal_bar_needed());

  // ---- selecting a row scrolls vertically only, never sideways ----
  auto pane_viewport = pane->get_viewport();
  pane_viewport->set_view_position(5, 0);
  CHECK(pane_viewport->get_view_position().x == 5);
  pane_tree->select_row(0);
  CHECK(pane_viewport->get_view_position().x == 5);

  // ---- a visible row count change revalidates the pane's preferred height ----
  auto pane_height = pane->get_preferred_size().height;
  pane_tree->set_visible_row_count(1);
  CHECK(pane_tree->get_visible_row_count() == 1);
  CHECK(not pane_tree->is_valid());
  CHECK(pane_tree->get_preferred_scrollable_viewport_size().height == pane_tree->get_row_height());
  CHECK(pane->get_preferred_size().height == pane_height - pane_tree->get_row_height());
  pane_tree->set_visible_row_count(-4);
  CHECK(pane_tree->get_visible_row_count() == 0);
  pane_tree->set_visible_row_count(20);

  // ---- a focus change repaints the selected row band, not the tree ----
  auto recording = std::make_shared<RecordingTreeCellRenderer>();
  tree->set_cell_renderer(recording);
  auto selected_row = size_t(tree->get_row_for_node(b));
  CHECK(tree->get_row_for_node(b) >= 0);
  tree->select_row(selected_row);

  auto settle = [&] {
    // The first pass can validate the frame and lay the tree out to its final
    // size, which damages the whole tree; the second pass clears that damage
    // so the focus probe below sees only what the focus listener requests.
    for (auto pass = 0; pass < 2; ++pass) {
      drain();
      auto captured = std::ostringstream { };
      auto *old_cout = std::cout.rdbuf(captured.rdbuf());
      screen.repaint_damaged();
      std::cout.rdbuf(old_cout);
    }
    recording->painted_rows.clear();
  };
  settle();

  auto check_focus_paint = [&](FocusEvent::Type type) {
    auto event = FocusEvent { tree, type, FocusEvent::Cause::ACTIVATION, false, nullptr };
    tree->dispatch_event(event);
    drain();
    auto captured = std::ostringstream { };
    auto *old_cout = std::cout.rdbuf(captured.rdbuf());
    screen.repaint_damaged();
    std::cout.rdbuf(old_cout);
    CHECK(not recording->painted_rows.empty());
    CHECK(std::all_of(recording->painted_rows.begin(), recording->painted_rows.end(), [&](size_t row) {
      return row == selected_row;
    }));
    recording->painted_rows.clear();
  };
  check_focus_paint(FocusEvent::FOCUS_GAINED);
  check_focus_paint(FocusEvent::FOCUS_LOST);

  // ---- the in-place editor: a field over the row, the gestures that commit
  // or cancel it, and the model update behind a commit ----
  tree->request_focus(FocusEvent::Cause::ACTIVATION);
  auto edit_row = size_t(tree->get_row_for_node(b));
  tree->select_row(edit_row);
  drain();
  auto width_before_rename = tree->get_preferred_size().width;

  tree->start_editing();
  CHECK(tree->is_editing());
  auto editor = tree->get_cell_editor();
  CHECK(editor);
  CHECK(editor->get_node() == b);
  auto edit_field = editor->get_text_field();
  CHECK(edit_field);
  CHECK(edit_field->is_visible());
  CHECK(edit_field->get_text() == "b");
  CHECK(edit_field->is_focus_owner());
  auto edit_bounds = tree->get_row_bounds(edit_row);
  CHECK(edit_field->get_x() == tree->get_text_x(tree->get_row_depth(edit_row)));
  CHECK(edit_field->get_y() == edit_bounds.y);
  CHECK(edit_field->get_height() == edit_bounds.height);
  CHECK(edit_field->get_width() > 0);
  // The field's own theme margin would shift the edited text off the row's
  // text origin; the editor zeroes it.
  auto edit_margin = edit_field->get_client_property<Insets>("TextField.Margin");
  CHECK((edit_margin and *edit_margin == Insets { 0, 0, 0, 0 }));

  edit_field->set_text("renamed");
  tree->stop_editing(true);
  CHECK((b->get_value() == CellValue { "renamed" }));
  CHECK(tree->get_text(b, tree->get_value(b)) == "renamed");
  CHECK(not tree->is_editing());
  CHECK(tree->is_focus_owner());
  CHECK(tree->get_row_count() == 5);
  CHECK(tree->get_preferred_size().height == 5 * row_height);
  CHECK(tree->get_preferred_size().width > width_before_rename);

  // Cancel keeps the node's text and reuses the field.
  tree->start_editing();
  CHECK(tree->is_editing());
  CHECK(editor->get_text_field() == edit_field);
  edit_field->set_text("nope");
  tree->stop_editing(false);
  CHECK((b->get_value() == CellValue { "renamed" }));
  CHECK(not tree->is_editing());

  // F2 starts editing the selected visible row.
  tree->select_row(size_t(tree->get_row_for_node(b)));
  tree->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  dispatch_key(frame, KeyEvent::VK_F2);
  CHECK(tree->is_editing());
  tree->stop_editing(false);

  // Enter reaches the field, whose ActionEvent the editor commits.
  tree->start_editing();
  edit_field->set_text("enter");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK((b->get_value() == CellValue { "enter" }));
  CHECK(not tree->is_editing());
  CHECK(tree->is_focus_owner());

  // Escape reaches the editor's window forwarder and cancels the edit.
  tree->start_editing();
  edit_field->set_text("escape");
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK((b->get_value() == CellValue { "enter" }));
  CHECK(not tree->is_editing());

  // A press on another row commits before the selection moves.
  tree->start_editing();
  edit_field->set_text("clicked");
  auto press_row = size_t(tree->get_row_for_node(a));
  dispatch_press(tree, tree->get_text_x(1), tree->get_row_bounds(press_row).y + tree->get_row_height() / 2);
  CHECK((b->get_value() == CellValue { "clicked" }));
  CHECK(not tree->is_editing());
  CHECK(tree->get_selection_model()->get_selected_node() == a);

  // A focus loss commits without taking the focus back from the new owner (a
  // menu click or a programmatic focus change). The click above selected a;
  // edit b again.
  tree->select_row(size_t(tree->get_row_for_node(b)));
  tree->start_editing();
  edit_field->set_text("focus loss");
  other->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK((b->get_value() == CellValue { "focus loss" }));
  CHECK(not tree->is_editing());
  CHECK(other->is_focus_owner());

  // Collapsing the ancestor of the row being edited cancels the edit instead
  // of leaving the field over an unrelated row.
  tree->set_expanded(a, true);
  tree->set_expanded(a1, true);
  CHECK(tree->get_row_for_node(a1x) >= 0);
  tree->select_row(size_t(tree->get_row_for_node(a1x)));
  tree->start_editing();
  edit_field->set_text("hidden edit");
  tree->set_expanded(a, false);
  CHECK(not tree->is_editing());
  CHECK((a1x->get_value() != CellValue { "hidden edit" }));

  // Removing the edited node from the model cancels: there is no row left to
  // write the text back to.
  tree->select_row(size_t(tree->get_row_for_node(b)));
  tree->start_editing();
  edit_field->set_text("removed edit");
  auto b_index = size_t { 0 };
  for (auto index = size_t { 0 }; index < root->get_child_count(); ++index) {
    if (root->get_child(index) == b) {
      b_index = index;
      break;
    }
  }
  model->remove_node(root, b_index);
  CHECK(not tree->is_editing());
  CHECK((b->get_value() == CellValue { "focus loss" }));
  CHECK(not b->get_parent());

  // Inserting a row above the edited one moves it; the field follows it.
  tree->select_row(size_t(tree->get_row_for_node(a)));
  tree->start_editing();
  auto moved_row = tree->get_row_for_node(a);
  auto before = make_tree_node("before");
  model->insert_node(root, before, 0);
  auto new_row = tree->get_row_for_node(a);
  CHECK(new_row == moved_row + 1);
  CHECK(edit_field->get_y() == tree->get_row_bounds(size_t(new_row)).y);
  model->remove_node(root, 0);
  tree->stop_editing(false);

  // ---- a typed node value displays formatted and keeps its type on an edit ----
  auto count = make_tree_node(int64_t { 7 });
  a->add(count);
  model->node_changed(a);
  tree->set_expanded(a, true);
  CHECK(tree->get_row_for_node(count) >= 0);
  CHECK(tree->get_text(count, tree->get_value(count)) == "7");
  CHECK((value_of(*model, count) == CellValue { int64_t { 7 } }));

  tree->select_row(size_t(tree->get_row_for_node(count)));
  tree->start_editing();
  CHECK(edit_field->get_text() == "7");
  edit_field->set_text("42");
  tree->stop_editing(true);
  CHECK((count->get_value() == CellValue { int64_t { 42 } }));
  CHECK(tree->get_text(count, tree->get_value(count)) == "42");

  tree->start_editing();
  edit_field->set_text("many");
  tree->stop_editing(true);
  CHECK((count->get_value() == CellValue { "many" }));
  CHECK(tree->get_text(count, tree->get_value(count)) == "many");

  a->remove(a->get_child_count() - 1);
  model->node_changed(a);

  // Swapping the model, the selection model or the editor cancels an edit.
  auto cancel_tree = make_component<Tree>();
  auto cancel_root = make_tree_node("cancel");
  cancel_root->add(make_tree_node("cancel child"));
  auto cancel_model = std::make_shared<DefaultTreeModel>(cancel_root);
  cancel_tree->set_model(cancel_model);
  cancel_tree->select_row(1);
  cancel_tree->start_editing();
  CHECK(cancel_tree->is_editing());
  cancel_tree->set_model(std::make_shared<DefaultTreeModel>(make_tree_node("other")));
  CHECK(not cancel_tree->is_editing());

  cancel_tree->select_row(0);
  cancel_tree->start_editing();
  CHECK(cancel_tree->is_editing());
  cancel_tree->set_selection_model(std::make_shared<TreeSelectionModel>());
  CHECK(not cancel_tree->is_editing());

  cancel_tree->select_row(0);
  cancel_tree->start_editing();
  CHECK(cancel_tree->is_editing());
  cancel_tree->set_cell_editor(std::make_shared<TreeCellEditor>());
  CHECK(not cancel_tree->is_editing());

  // ---- set_model: the selection clears after the new rows exist, and a leaf
  // root starts collapsed ----
  auto ordering_tree = make_component<Tree>();
  auto first_root = make_tree_node("first");
  first_root->add(make_tree_node("first child"));
  ordering_tree->set_model(std::make_shared<DefaultTreeModel>(first_root));
  ordering_tree->select_row(1);
  auto observed_rows = size_t(0);
  ordering_tree->get_selection_model()->add_listener([&](TreeSelectionEvent &e) {
    if (not e.new_node) {
      observed_rows = ordering_tree->get_row_count();
    }
  });
  auto second_root = make_tree_node("second");
  second_root->add(make_tree_node("s1"));
  second_root->add(make_tree_node("s2"));
  ordering_tree->set_model(std::make_shared<DefaultTreeModel>(second_root));
  CHECK(observed_rows == 3); // the listener saw the new model's rows
  CHECK(ordering_tree->get_row_count() == 3);

  auto leaf_tree = make_component<Tree>();
  auto leaf = make_tree_node("leaf");
  leaf_tree->set_model(std::make_shared<DefaultTreeModel>(leaf));
  CHECK(leaf_tree->get_row_count() == 1);
  CHECK(not leaf_tree->is_expanded(leaf));

  // ---- a re-rooted subtree keeps its model-relative depth ----
  CHECK(a1->get_parent().get() == a.get());
  tree->set_model(std::make_shared<DefaultTreeModel>(a1));
  CHECK(tree->get_row_count() == 2);
  CHECK(tree->get_row_depth(0) == 0);
  CHECK(tree->get_node_for_row(0) == a1);
  CHECK(tree->get_row_depth(1) == 1);
  CHECK(tree->get_node_for_row(1) == a1x);
  CHECK(tree->get_row_depth(2) == 0);

  // ---- line wrap: a long row grows to its wrapped line count, and every
  // geometry lookup follows the per-row heights ----
  auto wrap_frame = make_component<Frame>();
  wrap_frame->set_size( { 80, 24 });
  auto wrap_content = wrap_frame->get_content_pane();
  auto wrap_tree = make_component<Tree>();
  auto wrap_root = make_tree_node("wrap root");
  auto wrap_branch = make_tree_node(std::string(120, 'x') + " tail");
  wrap_branch->add(make_tree_node("wrap leaf"));
  wrap_root->add(wrap_branch);
  auto wrap_model = std::make_shared<DefaultTreeModel>(wrap_root);
  wrap_tree->set_model(wrap_model);
  wrap_content->add(wrap_tree);
  wrap_frame->set_visible(true);
  drain();

  // Wrapping off keeps one base line per row and a uniform row grid.
  CHECK(not wrap_tree->is_line_wrap());
  CHECK(wrap_tree->get_row_count() == 2);
  CHECK(wrap_tree->get_row_height(0) == row_height);
  CHECK(wrap_tree->get_row_height(1) == row_height);
  CHECK(wrap_tree->get_row_y(1) == row_height);
  CHECK(wrap_tree->get_row_at(row_height) == 1);
  CHECK(wrap_tree->get_row_at(2 * row_height) == -1);
  CHECK(wrap_tree->get_preferred_size().height == 2 * row_height);

  // Turning wrap on re-measures against the assigned width: the long node
  // becomes taller while the short one keeps one line.
  wrap_tree->set_line_wrap(true);
  CHECK(wrap_tree->is_line_wrap());
  auto tall_height = wrap_tree->get_row_height(1);
  CHECK(tall_height > row_height);
  CHECK(wrap_tree->get_row_height(0) == row_height);
  CHECK(wrap_tree->get_row_y(1) == row_height);
  CHECK(wrap_tree->get_row_y(2) == row_height + tall_height);
  CHECK(wrap_tree->get_row_bounds(1) == (Rectangle { 0, row_height, wrap_tree->get_width(), tall_height }));
  CHECK(wrap_tree->get_row_at(row_height) == 1);
  CHECK(wrap_tree->get_row_at(row_height + tall_height - 1) == 1);
  CHECK(wrap_tree->get_row_at(row_height + tall_height) == -1);
  auto wrap_handle = wrap_tree->get_handle_bounds(1);
  CHECK(wrap_handle.y == row_height);
  CHECK(wrap_handle.height == tall_height);
  CHECK(wrap_tree->get_handle_bounds(0).height == row_height);
  CHECK(wrap_tree->get_preferred_size().height == row_height + tall_height);
  CHECK(wrap_tree->get_preferred_scrollable_viewport_size().height == row_height + tall_height);

  // An expansion damages from the toggled row to the new end, measured with
  // the row's own bounds; the wrapped node's lines sit inside the band.
  wrap_tree->set_cell_renderer(recording);
  settle();
  wrap_tree->set_expanded(wrap_branch, true);
  screen.repaint_damaged();
  // The band starts at the toggled row's own top, never at row 0, and covers
  // the rows the expansion appended.
  CHECK(std::all_of(recording->painted_rows.begin(), recording->painted_rows.end(), [](size_t row) {
    return row >= 1;
  }));
  CHECK(std::find(recording->painted_rows.begin(), recording->painted_rows.end(), size_t(2)) != recording->painted_rows.end());
  recording->painted_rows.clear();
  wrap_frame->set_visible(false);
  drain();

  // ---- a hidden root puts its children at the top level ----
  auto rootless_tree = make_component<Tree>();
  auto rootless_root = make_tree_node("root");
  auto rootless_first = make_tree_node("first");
  rootless_first->add(make_tree_node("first child"));
  rootless_root->add(rootless_first);
  rootless_root->add(make_tree_node("second"));
  rootless_tree->set_model(std::make_shared<DefaultTreeModel>(rootless_root));
  CHECK(rootless_tree->is_root_visible());
  CHECK(rootless_tree->get_row_count() == 3);
  rootless_tree->set_root_visible(false);
  CHECK(not rootless_tree->is_root_visible());
  CHECK(rootless_tree->get_row_count() == 2);
  CHECK(rootless_tree->get_node_for_row(0) == rootless_first);
  CHECK(rootless_tree->get_row_depth(0) == 0);
  CHECK(rootless_tree->get_row_for_node(rootless_root) == -1);

  // The hidden root stays expanded; a collapse cannot leave the tree blank.
  rootless_tree->set_expanded(rootless_root, false);
  CHECK(rootless_tree->is_expanded(rootless_root));
  CHECK(rootless_tree->get_row_count() == 2);

  // A root selection has no row to show on, so hiding the root clears it.
  rootless_tree->set_root_visible(true);
  CHECK(rootless_tree->get_row_count() == 3);
  rootless_tree->select_row(0);
  CHECK(rootless_tree->get_selection_model()->get_selected_node() == rootless_root);
  rootless_tree->set_root_visible(false);
  CHECK(not rootless_tree->get_selection_model()->get_selected_node());
  CHECK(rootless_tree->get_row_count() == 2);

  frame->set_visible(false);
  drain();
}
