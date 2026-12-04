#pragma once

#include <tui++/Color.h>
#include <tui++/Panel.h>

#include <tui++/event/ChangeEvent.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tui {

class Frame;
class TextField;
class ColorSwatch;
class ColorTextLine;

// Swing's JColorChooser adapted to the terminal: a preset swatch grid, three
// RGB entry fields, a preview and a hex label. The widget is a Panel, so a
// program can embed it or use show_dialog for the usual modal picker.
class ColorChooser: public ComponentExtension<Panel, ChangeEvent> {
  using base = ComponentExtension<Panel, ChangeEvent>;

  Color color { 255, 255, 255 };

  // Set while set_color writes the fields, so their ChangeEvents do not
  // bounce back into the chooser.
  bool updating = false;

  std::shared_ptr<TextField> red_field;
  std::shared_ptr<TextField> green_field;
  std::shared_ptr<TextField> blue_field;
  std::shared_ptr<ColorSwatch> preview;
  std::shared_ptr<ColorTextLine> hex_label;
  std::vector<std::shared_ptr<ColorSwatch>> swatches;

public:
  // The color the fields currently spell, or the last valid one while a field
  // holds text that is not a number.
  Color get_color() const;

  // Moves the swatches, the fields and the preview to `color`; fires a
  // ChangeEvent when the color actually changes.
  void set_color(Color const &color);

  // A modal dialog holding a ColorChooser with OK and Cancel (Enter clicks OK,
  // Escape cancels). Returns the picked color, or nothing on Cancel.
  static std::optional<Color> show_dialog(std::shared_ptr<Frame> const &owner, std::string const &title, Color initial = Color { 255, 255, 255 });

protected:
  ColorChooser();

  // The children are built here, not in the constructor: add() resolves
  // shared_from_this, which only exists once make_component took ownership.
  void init() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  void update_fields();
  void update_preview();
  void on_fields_changed();
};

}
