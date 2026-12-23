// Exercises the UI delegates' component listeners across a live UI reinstall:
// when an application listener reinstalls a component's UI in the middle of an
// event dispatch, the event snapshot still reaches the live delegate.

#include <tui++/Button.h>
#include <tui++/ButtonModel.h>
#include <tui++/ComboBox.h>
#include <tui++/Frame.h>
#include <tui++/IconButton.h>
#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/MarkdownView.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Screen.h>
#include <tui++/ScrollBar.h>
#include <tui++/ScrollPane.h>
#include <tui++/SearchField.h>
#include <tui++/Table.h>
#include <tui++/Slider.h>
#include <tui++/TextArea.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/Tree.h>
#include <tui++/Viewport.h>
#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/DefaultTreeModel.h>
#include <tui++/tree/TreeSelectionModel.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/GraphView.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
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

namespace {

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

// Installs a listener that reinstalls the component's UI on the first event it
// sees. A follow-up update_ui_tree moves the delegate's own listener after it,
// so the reinstall destroys the delegate the in-flight snapshot still holds.
template<typename Event, typename ComponentT>
void reinstall_on_first_event(ComponentT &component, std::function<void(Event &)> &listener) {
  auto armed = std::make_shared<bool>(true);
  auto weak_component = component.weak_from_this();
  listener = [weak_component, armed](Event &) {
    if (*armed) {
      *armed = false;
      if (auto component = weak_component.lock()) {
        laf::update_ui_tree(*component);
      }
    }
  };
  component.add_listener(listener);
}

void press(Component &component, int x, int y) {
  auto event = MousePressEvent { component.shared_from_this(), MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, x, y, false };
  component.dispatch_event(event);
  drain();
}

void press_center(Component &component) {
  press(component, component.get_width() / 2, component.get_height() / 2);
}

void key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
}

}

void test_LiveReinstall() {
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 20 });
  auto content = frame->get_content_pane();
  frame->set_visible(true);

  // ---- Button: the press still arms and presses the model ----
  auto button = make_component<Button>("Press");
  content->add(button);
  frame->validate();
  drain();
  std::function<void(MousePressEvent &)> button_reinstall;
  reinstall_on_first_event(*button, button_reinstall);
  laf::update_ui_tree(*button);
  drain();
  press_center(*button);
  CHECK(button->get_model()->is_pressed());
  content->remove(button);

  // ---- List: the press still selects the row ----
  auto list = make_component<List>(std::make_shared<DefaultListModel>(std::vector<std::string> { "one", "two", "three" }));
  content->add(list);
  frame->validate();
  drain();
  std::function<void(MousePressEvent &)> list_reinstall;
  reinstall_on_first_event(*list, list_reinstall);
  laf::update_ui_tree(*list);
  drain();
  press(*list, 1, 1);
  CHECK(list->get_selected_index() == 1);
  content->remove(list);

  // ---- TextField and TextArea: the press still takes the focus ----
  auto field = make_component<TextField>("text", 12);
  content->add(field);
  frame->validate();
  drain();
  std::function<void(MousePressEvent &)> field_reinstall;
  reinstall_on_first_event(*field, field_reinstall);
  laf::update_ui_tree(*field);
  drain();
  press_center(*field);
  CHECK(field->is_focus_owner());
  content->remove(field);

  auto area = make_component<TextArea>();
  content->add(area);
  frame->validate();
  drain();
  std::function<void(MousePressEvent &)> area_reinstall;
  reinstall_on_first_event(*area, area_reinstall);
  laf::update_ui_tree(*area);
  drain();
  press_center(*area);
  CHECK(area->is_focus_owner());
  content->remove(area);

  // ---- Tree: the press still selects the row under the pointer ----
  auto tree = make_component<Tree>();
  auto root = make_tree_node("root");
  auto child = make_tree_node("child");
  root->add(child);
  tree->set_model(std::make_shared<DefaultTreeModel>(root));
  content->add(tree);
  frame->validate();
  drain();
  std::function<void(MousePressEvent &)> tree_reinstall;
  reinstall_on_first_event(*tree, tree_reinstall);
  laf::update_ui_tree(*tree);
  drain();
  auto row_bounds = tree->get_row_bounds(1);
  press(*tree, tree->get_cell_width(), row_bounds.y + row_bounds.height / 2);
  CHECK(tree->get_selection_model()->get_selected_node() == child);
  content->remove(tree);

  // ---- ComboBox: the press still opens the dropdown ----
  auto combo = make_component<ComboBox>(std::vector<std::string> { "one", "two" });
  content->add(combo);
  frame->validate();
  drain();
  std::function<void(MousePressEvent &)> combo_reinstall;
  reinstall_on_first_event(*combo, combo_reinstall);
  laf::update_ui_tree(*combo);
  drain();
  press(*combo, 1, 1);
  CHECK(combo->is_popup_visible());
  combo->set_popup_visible(false);
  content->remove(combo);

  // ---- Slider: the press on the track still moves the value ----
  auto slider = make_component<Slider>(0, 255);
  content->add(slider);
  frame->validate();
  slider->set_value(0);
  drain();
  std::function<void(MousePressEvent &)> slider_reinstall;
  reinstall_on_first_event(*slider, slider_reinstall);
  laf::update_ui_tree(*slider);
  drain();
  press_center(*slider);
  CHECK(slider->get_value() > 100 and slider->get_value() < 155);
  content->remove(slider);

  // ---- ScrollBar: the arrow press still steps the model ----
  auto bar = make_component<ScrollBar>(Orientation::VERTICAL);
  bar->get_model()->set_range_properties(0, 10, 0, 100);
  bar->set_unit_increment(1);
  content->add(bar);
  frame->validate();
  drain();
  auto bar_height = bar->get_height();
  CHECK(bar_height > 2);
  std::function<void(MousePressEvent &)> bar_reinstall;
  reinstall_on_first_event(*bar, bar_reinstall);
  laf::update_ui_tree(*bar);
  drain();
  press(*bar, 1, bar_height - 1);
  CHECK(bar->get_value() == 1);
  content->remove(bar);

  // ---- Menu: the release still opens the pulldown ----
  auto menu_bar = make_component<MenuBar>();
  auto menu = make_component<Menu>("File");
  menu->add(make_component<MenuItem>("Dump"));
  menu_bar->add(menu);
  frame->set_menu_bar(menu_bar);
  frame->validate();
  drain();
  std::function<void(MousePressEvent &)> menu_reinstall;
  reinstall_on_first_event(*menu, menu_reinstall);
  laf::update_ui_tree(*menu);
  drain();
  auto release = MousePressEvent { menu, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, menu->get_width() / 2, menu->get_height() / 2, false };
  menu->dispatch_event(release);
  drain();
  CHECK(menu->is_popup_menu_visible());
  menu->set_popup_menu_visible(false);

  frame->set_visible(false);
  drain();

  // ---- MarkdownView: the press still sets the context and takes the focus,
  // and the key forwarder still scrolls after a reinstall ----
  auto md_frame = make_component<Frame>();
  md_frame->set_size({ 40, 6 });
  auto md_pane = make_component<ScrollPane>();
  md_frame->add(md_pane);
  auto view = make_component<MarkdownView>();
  md_pane->set_viewport_view(view);
  view->set_markdown("alpha\n\nsecond\n\nthird\n\nfourth\n\nfifth\n\nsixth\n\nseventh\n");
  md_frame->set_visible(true);
  md_frame->validate();
  drain();

  std::function<void(MousePressEvent &)> view_reinstall;
  reinstall_on_first_event(*view, view_reinstall);
  laf::update_ui_tree(*view);
  drain();
  press(*view, 1, 0);
  CHECK(view->is_focus_owner());
  CHECK(view->context_text().find("alpha") != std::string::npos);

  laf::update_ui_tree(*view);
  drain();
  auto viewport = md_pane->get_viewport();
  CHECK(viewport and viewport->get_view_position().y == 0);
  key(md_frame, KeyEvent::VK_DOWN);
  CHECK(viewport->get_view_position().y > 0);

  // A table child's press still reaches the view's context across a child UI
  // reinstall.
  view->set_markdown("| H |\n| --- |\n| [cell](https://cell.example) |");
  md_frame->validate();
  drain();
  md_frame->validate();
  drain();
  auto table = std::dynamic_pointer_cast<Table>(view->get_component(0));
  CHECK(table != nullptr);
  auto table_metrics = screen.get_text_metrics();
  CHECK(table_metrics != nullptr);
  auto table_cell = table->get_cell_bounds(0, 0);
  auto table_link_x = table_cell.x + table->get_cell_text_x(0, 0) + std::max(1, table_metrics->get_char_width('M') / 2);
  auto table_link_y = table_cell.y + std::max(1, table_metrics->get_line_height()) / 2;
  std::function<void(MousePressEvent &)> table_reinstall;
  reinstall_on_first_event(*table, table_reinstall);
  laf::update_ui_tree(*table);
  drain();
  press(*table, table_link_x, table_link_y);
  CHECK(view->context_link() == "https://cell.example");

  md_frame->set_visible(false);
  drain();

  // ---- GraphView: the press still takes the focus and selects the label, and
  // the key forwarder still navigates after a reinstall ----
  auto graph_frame = make_component<Frame>();
  graph_frame->set_size({ 40, 10 });
  auto graph_pane = make_component<ScrollPane>();
  graph_frame->add(graph_pane);
  auto graph_view = make_component<GraphView>();
  graph_pane->set_viewport_view(graph_view);
  auto graph_scene = std::make_shared<GraphScene>();
  graph_scene->size = { 30, 8 };
  auto first = GraphSceneNode { };
  first.bounds = { 1, 1, 7, 3 };
  first.label = "first";
  graph_scene->nodes.push_back(first);
  auto second = GraphSceneNode { };
  second.bounds = { 12, 1, 7, 3 };
  second.label = "second";
  graph_scene->nodes.push_back(second);
  graph_view->set_scene(graph_scene);
  graph_frame->set_visible(true);
  graph_frame->validate();
  drain();

  std::function<void(MousePressEvent &)> graph_reinstall;
  reinstall_on_first_event(*graph_view, graph_reinstall);
  laf::update_ui_tree(*graph_view);
  drain();
  press(*graph_view, 2, 2);
  CHECK(graph_view->is_focus_owner());
  CHECK((graph_view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));

  laf::update_ui_tree(*graph_view);
  drain();
  graph_view->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  key(graph_frame, KeyEvent::VK_RIGHT);
  CHECK((graph_view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));

  graph_frame->set_visible(false);
  drain();

  // ---- SearchField: the field change still toggles the clear button and
  // Escape still clears after a reinstall ----
  auto search_frame = make_component<Frame>();
  search_frame->set_size({ 40, 6 });
  auto search = make_component<SearchField>(10);
  search_frame->add(search);
  search_frame->set_visible(true);
  search_frame->validate();
  drain();

  auto armed = std::make_shared<bool>(true);
  auto weak_search = std::weak_ptr<SearchField> { search };
  std::function<void(ChangeEvent &)> search_reinstall = [weak_search, armed](ChangeEvent &) {
    if (*armed) {
      *armed = false;
      if (auto search = weak_search.lock()) {
        laf::update_ui_tree(*search);
      }
    }
  };
  search->get_field()->add_listener(search_reinstall);
  laf::update_ui_tree(*search);
  drain();
  search->set_text("alpha");
  CHECK(search->get_clear_button()->is_visible());
  search->get_field()->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  key(search_frame, KeyEvent::VK_ESCAPE);
  CHECK(search->get_text().empty());

  search_frame->set_visible(false);
  drain();
}
