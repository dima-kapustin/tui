// Exercises the ColorChooser: the preview/field/slider surface, the editable
// hex field, the palette switching, the ChangeEvent it fires when the color
// moves, and the accept event a host closes on.
#include <tui++/ColorChooser.h>

#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Slider.h>
#include <tui++/Symbols.h>
#include <tui++/TextField.h>
#include <tui++/Timer.h>
#include <tui++/Viewport.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/PaintSnapshot.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

static void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code) {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

void test_ColorChooser() {
  terminal.set_type("text");

  auto chooser = make_component<ColorChooser>();

  auto changes = 0;
  chooser->add_listener([&changes](ChangeEvent &) {
    ++changes;
  });
  auto accepts = 0;
  chooser->add_listener([&accepts](ActionEvent &e) {
    if (e.action_command == ColorChooser::ACCEPT_COMMAND) {
      ++accepts;
    }
  });

  chooser->set_color(Color { 12, 34, 56 });
  CHECK((chooser->get_color() == Color { 12, 34, 56 }));
  CHECK(changes == 1);
  CHECK(not chooser->get_preferred_size().empty());

  // The pane fires the host's accept event; it is not a color change.
  chooser->accept();
  CHECK(accepts == 1);
  CHECK(changes == 1);

  // The layout is one padded content panel with the preview, the hex row,
  // R, G, B, the palette combo, the swatch grid and the true-color plane.
  CHECK(chooser->get_component_count() == 1);
  auto content = chooser->get_component(0);
  CHECK(content and content->get_component_count() == 8);

  // The hex field under the preview edits the color; the short #RGB form
  // expands to #RRGGBB when the edit is committed. It sits in a trailing row
  // so its right edge follows the channel fields'.
  auto hex_row = content->get_component(1);
  auto hex_field = std::dynamic_pointer_cast<TextField>(hex_row->get_component(0));
  CHECK(hex_field);
  CHECK(hex_field->get_text() == "#0C2238");
  auto changes_before = changes;
  hex_field->set_text("#0f0");
  CHECK((chooser->get_color() == Color { 0, 255, 0 }));
  CHECK(changes == changes_before + 1);
  hex_field->post_action_event();
  CHECK(hex_field->get_text() == "#00FF00");

  // Text that is not a color keeps the last valid one and fires nothing.
  changes_before = changes;
  hex_field->set_text("#12");
  CHECK((chooser->get_color() == Color { 0, 255, 0 }));
  CHECK(changes == changes_before);

  // A channel field edits the color; the slider and the hex field follow.
  auto red_row = content->get_component(2);
  auto red_field = std::dynamic_pointer_cast<TextField>(red_row->get_component(2));
  auto red_slider = std::dynamic_pointer_cast<Slider>(red_row->get_component(1));
  CHECK(red_field and red_slider);
  red_field->set_text("255");
  CHECK((chooser->get_color() == Color { 255, 255, 0 }));
  CHECK(red_slider->get_value() == 255);
  CHECK(hex_field->get_text() == "#FFFF00");

  red_slider->set_value(0);
  CHECK((chooser->get_color() == Color { 0, 255, 0 }));
  CHECK(red_field->get_text() == "0");

  // The palette combo starts on the built-in ANSI 16 palette and drives the
  // grid; set_palettes replaces the list, set_palette_index the shown one.
  auto palette_combo = std::dynamic_pointer_cast<ComboBox>(content->get_component(5));
  CHECK(palette_combo);
  CHECK(palette_combo->get_item_count() == 9);
  CHECK(palette_combo->get_item_at(0) == "ANSI 16");
  CHECK(chooser->get_palettes()[4].type == ColorPalette::Type::DENSE);
  CHECK(chooser->get_palettes()[4].colors.size() == 88);
  CHECK(chooser->get_palettes()[5].type == ColorPalette::Type::DENSE);
  CHECK(chooser->get_palettes()[6].type == ColorPalette::Type::TRUE_COLOR);
  auto palette_scroll = std::dynamic_pointer_cast<ScrollPane>(content->get_component(6));
  CHECK(palette_scroll and palette_scroll->get_viewport());
  auto plane = content->get_component(7);
  auto grid = palette_scroll->get_viewport()->get_view();
  CHECK(grid and grid->get_component_count() == 16);

  // A host packs the pane once: every swatch palette keeps the same height,
  // so switching to a dense palette cannot spill the grid (and the scroll
  // bar's down arrow) out of the window.
  auto ansi_height = chooser->get_preferred_size().height;

  // A live UI reinstall keeps the fields and the sliders wired to the
  // chooser.
  laf::update_ui_tree(*chooser);
  hex_field->set_text("#123456");
  CHECK((chooser->get_color() == Color { 0x12, 0x34, 0x56 }));
  red_slider->set_value(200);
  CHECK(chooser->get_color().red() == 200);
  CHECK(red_field->get_text() == "200");

  // A listener that reinstalls the UI during the dispatch still reaches the
  // new delegate: the hex edit updates the chooser.
  auto armed = std::make_shared<bool>(true);
  auto weak_chooser = std::weak_ptr<ColorChooser> { chooser };
  auto reinstall_hex = std::function<void(ChangeEvent &)> { [weak_chooser, armed](ChangeEvent &) {
    if (*armed) {
      *armed = false;
      if (auto chooser = weak_chooser.lock()) {
        laf::update_ui_tree(*chooser);
      }
    }
  } };
  hex_field->add_listener(reinstall_hex);
  laf::update_ui_tree(*chooser); // move the delegate's listener after the app listener
  hex_field->set_text("#00ff00");
  CHECK((chooser->get_color() == Color { 0, 255, 0 }));
  hex_field->remove_listener(reinstall_hex);

  // The dense 88-color table paints one-cell swatches and scrolls its rows.
  chooser->set_palette_index(4);
  CHECK(grid->get_component_count() == 88);
  CHECK(grid->get_component(0)->get_preferred_size().width == 1);
  CHECK(palette_scroll->is_visible());
  CHECK(chooser->get_preferred_size().height == ansi_height);

  // Laid out, the dense grid takes the viewport's width and its sixteen
  // columns split it, so the palette fills the pane instead of leaving
  // margins around fixed one-cell swatches. The hex row's right edge follows
  // the channel fields' right edge.
  {
    auto stretch_frame = make_component<Frame>();
    stretch_frame->set_size({ 60, 20 });
    stretch_frame->add(chooser);
    stretch_frame->set_visible(true);
    while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    }
    chooser->validate();

    auto red_row = content->get_component(2);
    CHECK(hex_row->get_width() == red_row->get_width());
    CHECK(hex_field->get_x() + hex_field->get_width() == hex_row->get_width());
    CHECK(red_field->get_x() + red_field->get_width() == red_row->get_width());

    CHECK(grid->get_width() == palette_scroll->get_viewport()->get_width());
    auto row_width = 0;
    for (std::size_t i = 0; i < 16; ++i) {
      CHECK(grid->get_component(i)->get_width() > 0);
      row_width += grid->get_component(i)->get_width();
    }
    CHECK(row_width == grid->get_width());

    // A normal palette tracks the width too: its swatches are laid out in the
    // wide viewport, not in a fixed 25-cell strip.
    chooser->set_palette_index(0);
    chooser->validate();
    CHECK(grid->get_width() == palette_scroll->get_viewport()->get_width());
    auto normal_row_width = 0;
    for (std::size_t i = 0; i < 16; ++i) {
      normal_row_width += grid->get_component(i)->get_width();
    }
    CHECK(normal_row_width <= grid->get_width());

    // The palette combo's listener survives a live reinstall: Down opens the
    // dropdown on the selected palette, the arrows move the highlight and
    // Enter commits the pick.
    laf::update_ui_tree(*chooser);
    palette_combo->request_focus(FocusEvent::Cause::ACTIVATION);
    CHECK(palette_combo->is_focus_owner());
    dispatch_key(stretch_frame, KeyEvent::VK_DOWN);
    for (auto i = 0; i != 4; ++i) {
      dispatch_key(stretch_frame, KeyEvent::VK_DOWN);
    }
    dispatch_key(stretch_frame, KeyEvent::VK_ENTER);
    CHECK(chooser->get_palette_index() == 4);
    CHECK(grid->get_component_count() == 88);
    chooser->set_palette_index(0);
    chooser->validate();

    // True Color shows the plane; a press and a drag through the screen
    // observer pick the red and green of the point, keeping the blue.
    chooser->set_palette_index(6);
    chooser->validate();
    CHECK(plane->is_visible());
    CHECK(plane->get_width() > 0 and plane->get_height() > 0);

    // The marker is a circle in the inverse of the point's color, on the
    // point's own face. A middle point keeps it clear of the frame edge.
    chooser->set_color(Color { 255, 127, 0 });
    chooser->validate();
    auto snapshot = util::PaintSnapshot::capture(screen.get_size());
    auto origin = convert_point_to_screen(0, 0, plane);
    auto marker = snapshot.at(origin.x + std::max(0, plane->get_width() - 1), origin.y + (plane->get_height() - 1) / 2);
    CHECK(marker.glyph == std::string(std::string_view(Symbols::CIRCLE_BLACK)));
    CHECK((marker.foreground == Color { 0, 127, 255 }));
    CHECK((marker.background == Color { 255, 128, 0 }));

    auto blue = chooser->get_color().blue();
    laf::update_ui_tree(*plane);
    auto press = MousePressEvent { plane, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, plane->get_width() / 4, plane->get_height() / 2, false };
    plane->dispatch_event(press);
    auto drag = MouseDragEvent { plane, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, plane->get_width() * 3 / 4, 0 };
    screen.notify_listeners(drag);
    auto release = MousePressEvent { plane, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, plane->get_width() * 3 / 4, 0, false };
    plane->dispatch_event(release);
    auto dragged = chooser->get_color();
    CHECK(dragged.red() > 100);
    CHECK(dragged.green() > 200);
    CHECK(dragged.blue() == blue);

    chooser->set_palette_index(0);
    stretch_frame->set_visible(false);
  }

  // The 256-color table keeps the same dense geometry.
  chooser->set_palette_index(5);
  CHECK(grid->get_component_count() == 256);
  CHECK(chooser->get_preferred_size().height == ansi_height);

  // True Color has no fixed swatches: its red-by-green plane replaces the
  // grid and feeds the sliders and the hex field, at the same pane height.
  chooser->set_palette_index(6);
  CHECK(grid->get_component_count() == 0);
  CHECK(not palette_scroll->is_visible());
  CHECK(plane->is_visible());
  CHECK(chooser->get_preferred_size().height == ansi_height);

  chooser->set_palette_index(0);
  CHECK(grid->get_component_count() == 16);
  CHECK(palette_scroll->is_visible());
  CHECK(not plane->is_visible());

  chooser->set_palettes({
    ColorPalette { "Trio", { RED_COLOR, GREEN_COLOR, BLUE_COLOR } },
    ColorPalette { "Five", { WHITE_COLOR, BLACK_COLOR, CYAN_COLOR, MAGENTA_COLOR, YELLOW_COLOR } },
  });
  CHECK(chooser->get_palettes().size() == 2);
  CHECK(palette_combo->get_item_count() == 2);
  CHECK(chooser->get_palette_index() == 0);
  CHECK(grid->get_component_count() == 3);

  chooser->set_palette_index(1);
  CHECK(chooser->get_palette_index() == 1);
  CHECK(palette_combo->get_selected_index() == 1);
  CHECK(grid->get_component_count() == 5);

  chooser->set_palette_index(9);
  CHECK(chooser->get_palette_index() == 1);

  // A double click on a swatch picks it and accepts it in one gesture.
  auto first = grid->get_component(0);
  laf::update_ui_tree(*first);
  changes_before = changes;
  auto accepts_before = accepts;
  auto click = MouseClickEvent { first, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, 2, false };
  first->dispatch_event(click);
  CHECK((chooser->get_color() == WHITE_COLOR));
  CHECK(changes == changes_before + 1);
  CHECK(accepts == accepts_before + 1);

  // A popup chooser takes the focus so its fields accept the keyboard. A
  // focusable popup activates the frame that owns it; the timer closes it
  // after the popup had its first turn.
  auto frame = make_component<Frame>();
  frame->set_size({ 60, 16 });
  auto owner = make_component<Panel>();
  frame->add(owner);
  frame->set_visible(true);
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }

  auto closer = std::shared_ptr<Timer> { };
  closer = std::make_shared<Timer>(std::chrono::milliseconds { 1 }, [&closer, frame] {
    screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE, InputEvent::NO_MODIFIERS);
    closer->stop();
  });
  closer->start();
  auto picked = ColorChooser::show_popup(owner, Point { 2, 2 }, Color { 10, 20, 30 });
  CHECK(not picked);

  frame->set_visible(false);
}
