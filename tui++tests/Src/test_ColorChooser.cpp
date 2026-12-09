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
#include <tui++/TextField.h>
#include <tui++/Timer.h>
#include <tui++/Viewport.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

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

  // The layout is one padded content panel with the preview, the hex field,
  // R, G, B, the palette combo and the swatch grid.
  CHECK(chooser->get_component_count() == 1);
  auto content = chooser->get_component(0);
  CHECK(content and content->get_component_count() == 7);

  // The hex field under the preview edits the color; the short #RGB form
  // expands to #RRGGBB when the edit is committed.
  auto hex_field = std::dynamic_pointer_cast<TextField>(content->get_component(1));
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
  auto grid = palette_scroll->get_viewport()->get_view();
  CHECK(grid and grid->get_component_count() == 16);

  // A host packs the pane once: every swatch palette keeps the same height,
  // so switching to a dense palette cannot spill the grid (and the scroll
  // bar's down arrow) out of the window.
  auto ansi_height = chooser->get_preferred_size().height;

  // The dense 88-color table paints one-cell swatches and scrolls its rows.
  chooser->set_palette_index(4);
  CHECK(grid->get_component_count() == 88);
  CHECK(grid->get_component(0)->get_preferred_size().width == 1);
  CHECK(palette_scroll->is_visible());
  CHECK(chooser->get_preferred_size().height == ansi_height);

  // Laid out, the dense grid takes the viewport's width and its sixteen
  // columns split it, so the palette fills the pane instead of leaving
  // margins around fixed one-cell swatches.
  {
    auto stretch_frame = make_component<Frame>();
    stretch_frame->set_size({ 60, 20 });
    stretch_frame->add(chooser);
    stretch_frame->set_visible(true);
    while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
    }
    CHECK(grid->get_width() == palette_scroll->get_viewport()->get_width());
    auto row_width = 0;
    for (std::size_t i = 0; i < 16; ++i) {
      CHECK(grid->get_component(i)->get_width() > 0);
      row_width += grid->get_component(i)->get_width();
    }
    CHECK(row_width == grid->get_width());
    stretch_frame->set_visible(false);
  }

  // The 256-color table keeps the same dense geometry.
  chooser->set_palette_index(5);
  CHECK(grid->get_component_count() == 256);
  CHECK(chooser->get_preferred_size().height == ansi_height);

  // True Color has no fixed swatches: the sliders and the hex field pick.
  chooser->set_palette_index(6);
  CHECK(grid->get_component_count() == 0);
  CHECK(not palette_scroll->is_visible());

  chooser->set_palette_index(0);
  CHECK(grid->get_component_count() == 16);
  CHECK(palette_scroll->is_visible());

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
