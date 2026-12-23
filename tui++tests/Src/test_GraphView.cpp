// Exercises GraphScene helpers and the GraphView text delegate: rounded node
// boxes, edge glyph merging, arrows, shortened labels with the coloured
// ellipsis, the hover overlay expansion and hit testing.
#include <tui++/BorderLayout.h>
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/ScrollPane.h>
#include <tui++/Viewport.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/GraphView.h>
#include <tui++/Screen.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/InputEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/PaintSnapshot.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code,
                  InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, modifiers);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

GraphScene make_traversal_scene(bool directed = true) {
  auto scene = GraphScene { };
  scene.size = { 40, 14 };
  scene.directed = directed;

  auto add_node = [&](Rectangle bounds, std::string label) {
    auto node = GraphSceneNode { };
    node.bounds = bounds;
    node.label = std::move(label);
    scene.nodes.push_back(std::move(node));
  };
  add_node({ 1, 1, 7, 3 }, "start");
  add_node({ 12, 1, 7, 3 }, "branch");
  add_node({ 23, 1, 7, 3 }, "left");
  add_node({ 12, 7, 7, 3 }, "right");
  add_node({ 23, 7, 7, 3 }, "other");

  auto add_edge = [&](std::size_t from, std::size_t to, std::vector<Point> points, std::string label = { }) {
    auto edge = GraphSceneEdge { };
    edge.points = std::move(points);
    edge.source_node = from;
    edge.target_node = to;
    edge.label = std::move(label);
    edge.head = scene.directed ? GraphEdgeHead::ARROW : GraphEdgeHead::NONE;
    scene.edges.push_back(std::move(edge));
  };
  add_edge(0, 1, { { 8, 2 }, { 9, 2 }, { 10, 2 }, { 11, 2 } }, "first");
  add_edge(0, 2, { { 4, 4 }, { 4, 5 }, { 26, 5 }, { 26, 4 } });
  add_edge(3, 0, { { 12, 8 }, { 11, 8 }, { 11, 4 } });
  add_edge(1, 3, { { 15, 4 }, { 15, 6 } });
  add_edge(1, 1, { { 19, 1 }, { 20, 1 }, { 20, 0 }, { 19, 0 } });
  return scene;
}

GraphScene make_highlight_scene() {
  auto scene = GraphScene { };
  scene.size = { 30, 12 };

  auto alpha = GraphSceneNode { };
  alpha.bounds = { 1, 1, 8, 3 };
  alpha.label = "alpha";
  alpha.border_color = Color { 10, 100, 200 };
  alpha.foreground_color = Color { 10, 100, 200 };
  scene.nodes.push_back(alpha);

  auto beta = GraphSceneNode { };
  beta.bounds = { 14, 1, 8, 3 };
  beta.label = "beta";
  beta.border_color = Color { 200, 100, 10 };
  beta.foreground_color = Color { 200, 100, 10 };
  scene.nodes.push_back(beta);

  auto round = GraphSceneNode { };
  round.bounds = { 20, 7, 8, 3 };
  round.label = "round";
  round.shape = GraphNodeShape::ROUNDED;
  round.border_color = Color { 40, 160, 90 };
  round.foreground_color = Color { 40, 160, 90 };
  scene.nodes.push_back(round);

  auto horizontal = GraphSceneEdge { };
  horizontal.points = { { 9, 2 }, { 10, 2 }, { 11, 2 }, { 12, 2 }, { 13, 2 } };
  horizontal.head = GraphEdgeHead::ARROW;
  horizontal.color = Color { 0, 180, 180 };
  scene.edges.push_back(horizontal);

  auto vertical = GraphSceneEdge { };
  vertical.points = { { 11, 0 }, { 11, 1 }, { 11, 2 }, { 11, 3 }, { 11, 4 } };
  vertical.head = GraphEdgeHead::NONE;
  vertical.color = Color { 220, 60, 60 };
  scene.edges.push_back(vertical);

  auto rounded = GraphSceneEdge { };
  rounded.points = { { 2, 5 }, { 3, 5 }, { 3, 6 } };
  rounded.head = GraphEdgeHead::NONE;
  rounded.rounded = true;
  rounded.color = Color { 40, 200, 80 };
  scene.edges.push_back(rounded);

  auto labelled = GraphSceneEdge { };
  labelled.points = { { 22, 4 }, { 23, 4 }, { 24, 4 } };
  labelled.head = GraphEdgeHead::NONE;
  labelled.color = Color { 200, 180, 60 };
  labelled.label = "hi";
  labelled.label_position = { 23, 4 };
  scene.edges.push_back(labelled);
  return scene;
}

GraphScene make_scene() {
  auto scene = GraphScene { };
  scene.size = { 40, 14 };

  auto node = GraphSceneNode { };
  node.bounds = { 6, 1, 10, 3 };
  node.label = "alpha-beta-gamma";
  node.label_max_width = 6;
  node.border_color = Color { 0, 200, 200 };
  node.foreground_color = Color { 0, 200, 200 };
  scene.nodes.push_back(node);

  auto rounded = GraphSceneNode { };
  rounded.bounds = { 22, 1, 8, 3 };
  rounded.label = "ok";
  rounded.shape = GraphNodeShape::ROUNDED;
  scene.nodes.push_back(rounded);

  auto down = GraphSceneEdge { };
  down.points = { { 11, 4 }, { 11, 5 }, { 11, 6 } };
  down.head = GraphEdgeHead::ARROW;
  down.color = Color { 220, 60, 60 };
  scene.edges.push_back(down);

  auto corner = GraphSceneEdge { };
  corner.points = { { 3, 7 }, { 4, 7 }, { 4, 8 } };
  corner.head = GraphEdgeHead::ARROW;
  corner.rounded = true;
  corner.color = Color { 220, 140, 40 };
  scene.edges.push_back(corner);

  auto labelled = GraphSceneEdge { };
  labelled.points = { { 10, 10 }, { 11, 10 }, { 12, 10 } };
  labelled.head = GraphEdgeHead::ARROW;
  labelled.color = Color { 80, 120, 230 };
  labelled.label = "very long edge label";
  labelled.label_position = { 12, 10 };
  labelled.label_max_width = 5;
  scene.edges.push_back(labelled);
  return scene;
}

}

void test_GraphView() {
  std::fprintf(stderr, "test_GraphView: boxes, edges, ellipsis and hover overlay\n");
  auto laf = screen.get_look_and_feel();
  laf->load_theme({ });

  CHECK((elide_label("abc", 0).text == "abc"));
  CHECK(not elide_label("abc", 0).truncated);
  CHECK(not elide_label("abc", 3).truncated);
  auto elided = elide_label("abcdef", 4);
  CHECK(elided.truncated);
  CHECK((elided.text == "abc"));
  CHECK((elided.width == 4));
  CHECK((elide_label("abcdef", 1).text.empty()));
  CHECK((graph_label_width("a\nlonger", 4) == 4));
  CHECK(graph_label_truncated("a\nlonger", 4));
  CHECK(not graph_label_truncated("a\nb", 4));

  auto const ellipsis = laf::LookAndFeel::get<std::optional<Color>>("GraphView.EllipsisColor");
  auto const hover_background = laf::LookAndFeel::get<std::optional<Color>>("GraphView.Hover.BackgroundColor");
  CHECK(ellipsis.has_value());
  CHECK(hover_background.has_value());

  auto const dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dimension);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto view = make_component<GraphView>();
  auto scene = std::make_shared<GraphScene>(make_scene());
  view->set_scene(scene);
  content->add(view, BorderLayout::CENTER);
  auto preferred = view->get_preferred_size();
  CHECK((preferred.width == scene->size.width));
  CHECK((preferred.height == scene->size.height));
  frame->set_visible(true);
  drain();

  auto const origin = view->get_location_on_screen();
  auto snapshot = util::PaintSnapshot::capture(dimension);
  auto cell = [&](int x, int y) -> util::PaintSnapshot::Cell const& {
    return snapshot.at(origin.x + x, origin.y + y);
  };

  // Node label elision: "alpha" plus the coloured ellipsis.
  CHECK((cell(6, 1).glyph == "┌"));
  CHECK((cell(6, 1).foreground == std::optional<Color> { Color { 0, 200, 200 } }));
  CHECK((cell(8, 2).glyph == "a"));
  CHECK((cell(12, 2).glyph == "a"));
  CHECK((cell(13, 2).glyph == "»"));
  CHECK((cell(13, 2).foreground == ellipsis));
  CHECK((cell(10, 2).foreground == std::optional<Color> { Color { 0, 200, 200 } }));

  // Rounded node corners and centered label.
  CHECK((cell(22, 1).glyph == "╭"));
  CHECK((cell(29, 3).glyph == "╯"));
  CHECK((cell(25, 2).glyph == "o"));
  CHECK((cell(26, 2).glyph == "k"));

  // Orthogonal edge run, arrow and rounded edge corner.
  CHECK((cell(11, 5).glyph == "│"));
  CHECK((cell(11, 5).foreground == std::optional<Color> { Color { 220, 60, 60 } }));
  CHECK((cell(11, 6).glyph == "↓"));
  CHECK((cell(4, 7).glyph == "╮"));
  CHECK((cell(4, 8).glyph == "↓"));

  // Shortened edge label on its pill.
  CHECK((cell(12, 10).glyph == "v"));
  CHECK((cell(15, 10).glyph == "y"));
  CHECK((cell(16, 10).glyph == "»"));
  CHECK((cell(16, 10).foreground == ellipsis));

  // Hit testing: only shortened labels are targets.
  CHECK((view->hit_test(8, 2) == GraphView::HoverTarget { GraphView::HoverKind::NODE, 0 }));
  CHECK((view->hit_test(25, 2).kind == GraphView::HoverKind::NONE));
  CHECK((view->hit_test(12, 10) == GraphView::HoverTarget { GraphView::HoverKind::EDGE, 2 }));

  // Hovering the node expands its box overlay to the full label.
  view->set_hover_target({ GraphView::HoverKind::NODE, 0 });
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK((cell(3, 2).glyph == "a"));
  CHECK((cell(9, 2).glyph == "b"));
  CHECK((cell(18, 2).glyph == "a"));
  CHECK((cell(2, 2).background == hover_background));
  CHECK((view->hit_test(8, 2) == GraphView::HoverTarget { GraphView::HoverKind::NODE, 0 }));
  CHECK((view->hit_test(3, 2) == GraphView::HoverTarget { GraphView::HoverKind::NODE, 0 }));

  view->set_hover_target({ });
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK((cell(13, 2).glyph == "»"));
  CHECK((cell(3, 2).glyph != "a"));

  // Hovering the edge label expands the pill in place.
  view->set_hover_target({ GraphView::HoverKind::EDGE, 2 });
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK((cell(5, 10).glyph == "v"));
  CHECK((cell(24, 10).glyph == "l"));
  CHECK((cell(4, 10).background == hover_background));
  CHECK((view->hit_test(5, 10) == GraphView::HoverTarget { GraphView::HoverKind::EDGE, 2 }));
  view->set_hover_target({ });
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK((cell(16, 10).glyph == "»"));

  // The hover listeners follow pointer moves and exits.
  view->dispatch_event<MouseMoveEvent>(InputEvent::NO_MODIFIERS, 12, 10);
  CHECK((view->get_hover_target() == GraphView::HoverTarget { GraphView::HoverKind::EDGE, 2 }));
  view->dispatch_event<MouseOverEvent>(MouseOverEvent::MOUSE_EXITED, InputEvent::NO_MODIFIERS, 0, 0);
  CHECK((view->get_hover_target().kind == GraphView::HoverKind::NONE));

  // Selection covers the labels in visual order and copies the full source
  // text, including the characters hidden by a width cap.
  auto const selection_background =
      laf::LookAndFeel::get<std::optional<Color>>("GraphView.SelectionBackgroundColor");
  auto const selection_foreground =
      laf::LookAndFeel::get<std::optional<Color>>("GraphView.SelectionForegroundColor");
  CHECK(selection_background.has_value());
  CHECK(selection_foreground.has_value());
  CHECK(not view->has_selection());
  view->select_all();
  drain();
  CHECK(view->has_selection());
  auto const selected = view->get_selected_labels();
  CHECK(selected.size() == 3);
  CHECK((selected[0] == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));
  CHECK((selected[1] == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));
  CHECK((selected[2] == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 2 }));
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK((cell(8, 2).background == selection_background));
  CHECK((cell(13, 2).foreground == selection_foreground));
  CHECK((cell(25, 2).background == selection_background));
  CHECK((cell(12, 10).background == selection_background));
  Clipboard::set_text("");
  view->copy();
  CHECK((Clipboard::get_text() == "alpha-beta-gamma\nok\nvery long edge label"));
  view->clear_selection();
  drain();
  CHECK(not view->has_selection());
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK((cell(8, 2).background != selection_background));

  // A left press selects one label; Shift+click extends the range. Drag
  // observers are released with the mouse release.
  view->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON,
                                        InputEvent::LEFT_BUTTON_DOWN, 8, 2, false);
  view->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON,
                                        InputEvent::NO_MODIFIERS, 8, 2, false);
  CHECK(view->has_selection());
  CHECK((view->get_selected_labels() ==
         std::vector<GraphView::LabelTarget> { { GraphView::LabelKind::NODE, 0 } }));
  view->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON,
                                        InputEvent::SHIFT_DOWN, 25, 2, false);
  view->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON,
                                        InputEvent::NO_MODIFIERS, 25, 2, false);
  CHECK((view->get_selected_labels() ==
         std::vector<GraphView::LabelTarget> { { GraphView::LabelKind::NODE, 0 },
                                                { GraphView::LabelKind::NODE, 1 } }));
  view->clear_selection();
  drain();

  // A drag from the pressed label extends the selection through the screen
  // drag observer until the release.
  view->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON,
                                        InputEvent::LEFT_BUTTON_DOWN, 8, 2, false);
  auto drag = MouseDragEvent { view, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, 25, 2 };
  view->dispatch_event(drag);
  CHECK((view->get_selected_labels() ==
         std::vector<GraphView::LabelTarget> { { GraphView::LabelKind::NODE, 0 },
                                                { GraphView::LabelKind::NODE, 1 } }));
  view->dispatch_event<MousePressEvent>(MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON,
                                        InputEvent::NO_MODIFIERS, 25, 2, false);
  view->clear_selection();
  drain();

  frame->set_visible(false);
  drain();
  laf->load_theme({ });
  std::fprintf(stderr, "test_GraphView: ok\n");
}

void test_GraphViewKeyboardTraversal() {
  std::fprintf(stderr, "test_GraphViewKeyboardTraversal: node and edge traversal\n");
  auto laf = screen.get_look_and_feel();
  laf->load_theme({ });

  auto const dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dimension);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto view = make_component<GraphView>();
  auto scene = std::make_shared<GraphScene>(make_traversal_scene(true));
  view->set_scene(scene);
  content->add(view, BorderLayout::CENTER);
  frame->set_visible(true);
  drain();
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(view->is_focus_owner());

  auto changes = 0;
  view->add_listener([&changes](ChangeEvent &) { ++changes; });

  // Plain arrows select nodes spatially; without a selection Down picks the
  // first node in reading order.
  dispatch_key(frame, KeyEvent::VK_DOWN);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::SHIFT_DOWN);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));
  CHECK((view->get_selection_anchor() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));
  CHECK(view->get_selected_labels().size() >= 2);
  view->clear_selection();
  drain();

  // Ctrl+Right enters edge choice on the first outgoing edge.
  view->select({ GraphView::LabelKind::NODE, 0 });
  drain();
  auto const before_enter = changes;
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 0 }));
  CHECK(changes == before_enter + 1);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));

  // Ctrl+Down/Up cycle only outgoing edges (edges 0 and 1), wrapping.
  dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 1 }));
  dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 0 }));
  dispatch_key(frame, KeyEvent::VK_UP, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 1 }));

  // Ctrl+Left cancels without changing the node selection.
  auto const before_cancel = changes;
  dispatch_key(frame, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN);
  CHECK(view->get_pending_edge().kind == GraphView::LabelKind::NONE);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));
  CHECK(changes == before_cancel + 1);

  // Ctrl+Right again chooses edge 0, and a second Ctrl+Right follows it.
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 0 }));
  drain();
  auto const hover_border = laf::LookAndFeel::get<std::optional<Color>>("GraphView.Hover.BorderColor");
  CHECK(hover_border.has_value());
  auto snapshot = util::PaintSnapshot::capture(dimension);
  auto const origin = view->get_location_on_screen();
  CHECK((snapshot.at(origin.x + 9, origin.y + 2).glyph == "━"));
  CHECK((snapshot.at(origin.x + 9, origin.y + 2).foreground == hover_border));
  auto const before_follow = changes;
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(view->get_pending_edge().kind == GraphView::LabelKind::NONE);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));
  CHECK(changes == before_follow + 1);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  CHECK((snapshot.at(origin.x + 9, origin.y + 2).glyph == "─"));

  // Self-loop: follow keeps the node and clears the chosen edge.
  view->select({ GraphView::LabelKind::NODE, 1 });
  drain();
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 3 }));
  dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 4 }));
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(view->get_pending_edge().kind == GraphView::LabelKind::NONE);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));

  // Plain node movement cancels an edge choice.
  view->select({ GraphView::LabelKind::NODE, 0 });
  drain();
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 0 }));
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(view->get_pending_edge().kind == GraphView::LabelKind::NONE);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));

  // Without keyboard navigation the traversal keys do nothing.
  view->select({ GraphView::LabelKind::NODE, 0 });
  drain();
  view->set_keyboard_navigation(false);
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(view->get_pending_edge().kind == GraphView::LabelKind::NONE);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 0 }));
  view->set_keyboard_navigation(true);

  // Undirected scenes traverse incident edges in both directions.
  view->set_scene(std::make_shared<GraphScene>(make_traversal_scene(false)));
  drain();
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  view->select({ GraphView::LabelKind::NODE, 0 });
  drain();
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 0 }));
  dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 1 }));
  dispatch_key(frame, KeyEvent::VK_DOWN, InputEvent::CTRL_DOWN);
  CHECK((view->get_pending_edge() == GraphView::LabelTarget { GraphView::LabelKind::EDGE, 2 }));
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(view->get_pending_edge().kind == GraphView::LabelKind::NONE);
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 3 }));

  // Setting a scene with a selection emits one ChangeEvent when it changes.
  auto changes_before_scene = changes;
  view->set_scene_with_selection(std::make_shared<GraphScene>(make_traversal_scene(true)),
                                 { GraphView::LabelKind::NODE, 1 }, { GraphView::LabelKind::NODE, 1 });
  CHECK((view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 1 }));
  CHECK(changes == changes_before_scene + 1);

  frame->set_visible(false);
  drain();

  // Keyboard selection reveals an offscreen node through the ancestor viewport.
  auto scroll_frame = make_component<Frame>();
  scroll_frame->set_size({ 20, 8 });
  auto scroll_content = scroll_frame->get_content_pane();
  scroll_content->set_layout(std::make_shared<BorderLayout>());
  auto scroll = make_component<ScrollPane>();
  auto scroll_view = make_component<GraphView>();
  scroll_view->set_scene(std::make_shared<GraphScene>(make_traversal_scene(true)));
  scroll->set_viewport_view(scroll_view);
  scroll_content->add(scroll, BorderLayout::CENTER);
  scroll_frame->set_visible(true);
  drain();
  scroll_view->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(scroll_view->is_focus_owner());
  dispatch_key(scroll_frame, KeyEvent::VK_END);
  CHECK((scroll_view->get_selection_caret() == GraphView::LabelTarget { GraphView::LabelKind::NODE, 4 }));
  auto viewport = scroll->get_viewport();
  CHECK(viewport != nullptr);
  CHECK(viewport->get_view_position().x > 0 or viewport->get_view_position().y > 0);
  scroll_frame->set_visible(false);
  drain();

  laf->load_theme({ });
  std::fprintf(stderr, "test_GraphViewKeyboardTraversal: ok\n");
}

void test_GraphViewHighlight() {
  std::fprintf(stderr, "test_GraphViewHighlight: path/subgraph highlighting\n");
  auto laf = screen.get_look_and_feel();
  laf->load_theme({ });

  auto const dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dimension);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto view = make_component<GraphView>();
  auto scene = std::make_shared<GraphScene>(make_highlight_scene());
  view->set_scene(scene);
  content->add(view, BorderLayout::CENTER);
  frame->set_visible(true);
  drain();

  auto const origin = view->get_location_on_screen();
  auto snapshot = util::PaintSnapshot::capture(dimension);
  auto cell = [&](int x, int y) -> util::PaintSnapshot::Cell const& {
    return snapshot.at(origin.x + x, origin.y + y);
  };
  auto refresh = [&] {
    snapshot = util::PaintSnapshot::capture(dimension);
  };

  auto highlight = GraphHighlight { { 2, 0, 0 }, { 2, 0, 2, 3 } };
  view->set_highlight(highlight);
  CHECK((view->get_highlight().nodes == std::vector<std::size_t> { 0, 2 }));
  CHECK((view->get_highlight().edges == std::vector<std::size_t> { 0, 2, 3 }));
  CHECK(view->is_node_highlighted(0));
  CHECK(not view->is_node_highlighted(1));
  CHECK(view->is_edge_highlighted(2));
  CHECK(not view->is_edge_highlighted(1));
  drain();
  refresh();

  // Double highlighted node border inherits the node color.
  CHECK((cell(1, 1).glyph == "╔"));
  CHECK((cell(2, 1).glyph == "═"));
  CHECK((cell(1, 2).glyph == "║"));
  CHECK((cell(1, 1).foreground == std::optional<Color> { Color { 10, 100, 200 } }));
  CHECK((cell(14, 1).glyph == "┌"));
  CHECK((cell(14, 2).glyph == "│"));
  // Rounded highlighted node keeps arc corners and takes the double stroke on its sides.
  CHECK((cell(20, 7).glyph == "╭"));
  CHECK((cell(21, 7).glyph == "═"));
  CHECK((cell(20, 8).glyph == "║"));
  CHECK((cell(27, 9).glyph == "╯"));

  // Highlighted edge is heavy and wins the shared junction over the normal edge.
  CHECK((cell(9, 2).glyph == "━"));
  CHECK((cell(10, 2).glyph == "━"));
  CHECK((cell(10, 2).foreground == std::optional<Color> { Color { 0, 180, 180 } }));
  CHECK((cell(11, 2).glyph == "╋"));
  CHECK((cell(11, 2).foreground == std::optional<Color> { Color { 0, 180, 180 } }));
  CHECK((cell(13, 2).glyph == "→"));
  CHECK((cell(13, 2).foreground == std::optional<Color> { Color { 0, 180, 180 } }));
  CHECK((cell(11, 0).glyph == "│"));
  CHECK((cell(11, 0).foreground == std::optional<Color> { Color { 220, 60, 60 } }));
  CHECK((cell(2, 5).glyph == "━"));
  CHECK((cell(3, 5).glyph == "╮"));
  CHECK((cell(3, 6).glyph == "┃"));
  CHECK((cell(2, 5).foreground == std::optional<Color> { Color { 40, 200, 80 } }));

  // An explicit style overrides the theme colors and dims unhighlighted elements.
  auto style = GraphHighlightStyle { };
  style.node_border_color = Color { 1, 2, 3 };
  style.node_background_color = Color { 4, 5, 6 };
  style.node_foreground_color = Color { 7, 8, 9 };
  style.edge_color = Color { 10, 11, 12 };
  style.edge_label_background_color = Color { 13, 14, 15 };
  style.edge_label_foreground_color = Color { 16, 17, 18 };
  style.dim_unhighlighted = true;
  style.dim_color = Color { 90, 91, 92 };
  view->set_highlight_style(style);
  drain();
  refresh();
  CHECK(view->get_highlight_style().has_value());
  CHECK((cell(2, 1).foreground == std::optional<Color> { Color { 1, 2, 3 } }));
  CHECK((cell(2, 2).glyph == "a"));
  CHECK((cell(2, 2).foreground == std::optional<Color> { Color { 7, 8, 9 } }));
  CHECK((cell(2, 2).background == std::optional<Color> { Color { 4, 5, 6 } }));
  CHECK((cell(10, 2).foreground == std::optional<Color> { Color { 10, 11, 12 } }));
  CHECK((cell(23, 4).glyph == "h"));
  CHECK((cell(23, 4).foreground == std::optional<Color> { Color { 16, 17, 18 } }));
  CHECK((cell(23, 4).background == std::optional<Color> { Color { 13, 14, 15 } }));
  CHECK((cell(14, 1).foreground == std::optional<Color> { Color { 90, 91, 92 } }));
  CHECK((cell(11, 0).foreground == std::optional<Color> { Color { 90, 91, 92 } }));

  // With no highlight there is no dimming, even while the style asks for it.
  view->clear_highlight();
  drain();
  refresh();
  CHECK(view->get_highlight().empty());
  CHECK((cell(14, 1).glyph == "┌"));
  CHECK((cell(14, 1).foreground == std::optional<Color> { Color { 200, 100, 10 } }));
  CHECK((cell(11, 0).foreground == std::optional<Color> { Color { 220, 60, 60 } }));

  // Clearing the style returns to the theme defaults; set_scene clears the highlight.
  view->set_highlight_style(std::nullopt);
  view->set_highlight({ { 0 }, { 0 } });
  drain();
  refresh();
  CHECK((cell(1, 1).glyph == "╔"));
  CHECK((cell(1, 1).foreground == std::optional<Color> { Color { 10, 100, 200 } }));
  CHECK((cell(10, 2).foreground == std::optional<Color> { Color { 0, 180, 180 } }));
  CHECK((cell(14, 1).foreground == std::optional<Color> { Color { 200, 100, 10 } }));
  view->set_scene(scene);
  CHECK(view->get_highlight().empty());
  CHECK(not view->is_node_highlighted(0));

  frame->set_visible(false);
  drain();
  laf->load_theme({ });
  std::fprintf(stderr, "test_GraphViewHighlight: ok\n");
}
