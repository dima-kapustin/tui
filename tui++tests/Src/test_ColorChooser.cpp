// Exercises the ColorChooser: the preview/field/slider surface, the ChangeEvent
// it fires when the color moves, and the accept event a host closes on.
#include <tui++/ColorChooser.h>

#include <tui++/Component.h>
#include <tui++/Slider.h>
#include <tui++/TextField.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>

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

  // The layout is preview, R, G, B, then two preset rows.
  CHECK(chooser->get_component_count() == 6);

  // A channel field edits the color; the slider follows the same value.
  auto red_row = chooser->get_component(1);
  auto red_field = std::dynamic_pointer_cast<TextField>(red_row->get_component(2));
  auto red_slider = std::dynamic_pointer_cast<Slider>(red_row->get_component(1));
  CHECK(red_field and red_slider);
  red_field->set_text("255");
  CHECK((chooser->get_color() == Color { 255, 34, 56 }));
  CHECK(red_slider->get_value() == 255);

  red_slider->set_value(0);
  CHECK((chooser->get_color() == Color { 0, 34, 56 }));
  CHECK(red_field->get_text() == "0");

  // A double click on a preset picks it and accepts it in one gesture.
  auto preset_row = chooser->get_component(4);
  CHECK(preset_row and preset_row->get_component_count() == 8);
  auto first = preset_row->get_component(0);
  auto changes_before = changes;
  auto accepts_before = accepts;
  auto click = MouseClickEvent { first, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, 2, false };
  first->dispatch_event(click);
  CHECK((chooser->get_color() == BLACK_COLOR));
  CHECK(changes == changes_before + 1);
  CHECK(accepts == accepts_before + 1);
}
