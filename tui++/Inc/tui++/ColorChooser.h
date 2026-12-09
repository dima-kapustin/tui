#pragma once

#include <tui++/Color.h>
#include <tui++/Panel.h>
#include <tui++/Point.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tui {

class Component;
class Frame;
class Slider;
class TextField;
class ColorSwatch;
class ColorTextLine;

// A terminal color picker pane: a preview with its hex, one R/G/B row of a
// slider and a number field each, and a preset swatch grid. The pane is a
// Panel, so a program can embed it, or use show_dialog/show_popup for the two
// usual hosts.
//
// A double-click on a swatch sets the color and fires ACCEPT_COMMAND; so does
// accept(), for a host's own OK button. The two hosts close on that event.
class ColorChooser: public ComponentExtension<Panel, ChangeEvent, ActionEvent> {
  using base = ComponentExtension<Panel, ChangeEvent, ActionEvent>;

public:
  constexpr static const char *ACCEPT_COMMAND = "accept";

  // The color the fields currently spell, or the last valid one while a field
  // holds text that is not a number.
  Color get_color() const;

  // Moves the preview, the fields and the sliders to `color`; fires a
  // ChangeEvent when the color actually changes.
  void set_color(Color const &color);

  // Fires ACCEPT_COMMAND with the current color. A host closes on it; a pane
  // embedded in a larger form can ignore it and read get_color() itself.
  void accept();

  // A modal dialog holding the pane with a caption and OK/Cancel (Enter clicks
  // OK, Escape cancels, a double-click accepts). Returns the picked color, or
  // nothing on Cancel.
  static std::optional<Color> show_dialog(std::shared_ptr<Frame> const &owner, std::string const &title, Color initial = Color { 255, 255, 255 });

  // A popup holding the pane at a screen position, for an editor that picks
  // in place: a double-click, Escape or a press outside closes it. Returns the
  // picked color, or nothing when it was dismissed.
  static std::optional<Color> show_popup(std::shared_ptr<Component> const &owner, Point const &location, Color initial = Color { 255, 255, 255 });

protected:
  ColorChooser();

  // The children are built here, not in the constructor: add() resolves
  // shared_from_this, which only exists once make_component took ownership.
  void init() override;

  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  void update_controls();
  void update_preview();
  void on_fields_changed();
  void on_sliders_changed();
  void on_swatch_pressed(Color color, bool accepted);

  Color color { 255, 255, 255 };

  // Set while set_color or a handler writes the other controls, so their
  // ChangeEvents do not bounce back into the chooser.
  bool updating = false;

  std::shared_ptr<TextField> red_field;
  std::shared_ptr<TextField> green_field;
  std::shared_ptr<TextField> blue_field;
  std::shared_ptr<Slider> red_slider;
  std::shared_ptr<Slider> green_slider;
  std::shared_ptr<Slider> blue_slider;
  std::shared_ptr<ColorSwatch> preview;
  std::shared_ptr<ColorTextLine> hex_label;
  std::vector<std::shared_ptr<ColorSwatch>> swatches;
};

}
