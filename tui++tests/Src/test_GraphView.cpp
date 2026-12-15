// Exercises GraphScene helpers and the GraphView text delegate: rounded node
// boxes, edge glyph merging, arrows, shortened labels with the coloured
// ellipsis, the hover overlay expansion and hit testing.
#include <tui++/BorderLayout.h>
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/GraphView.h>
#include <tui++/Screen.h>
#include <tui++/event/InputEvent.h>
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
  rounded.rounded = true;
  scene.nodes.push_back(rounded);

  auto down = GraphSceneEdge { };
  down.points = { { 11, 4 }, { 11, 5 }, { 11, 6 } };
  down.arrow = true;
  down.color = Color { 220, 60, 60 };
  scene.edges.push_back(down);

  auto corner = GraphSceneEdge { };
  corner.points = { { 3, 7 }, { 4, 7 }, { 4, 8 } };
  corner.arrow = true;
  corner.rounded = true;
  corner.color = Color { 220, 140, 40 };
  scene.edges.push_back(corner);

  auto labelled = GraphSceneEdge { };
  labelled.points = { { 10, 10 }, { 11, 10 }, { 12, 10 } };
  labelled.arrow = true;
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

  frame->set_visible(false);
  drain();
  laf->load_theme({ });
  std::fprintf(stderr, "test_GraphView: ok\n");
}
