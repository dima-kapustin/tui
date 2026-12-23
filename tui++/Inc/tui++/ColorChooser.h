#pragma once

#include <tui++/Color.h>
#include <tui++/Panel.h>
#include <tui++/Point.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tui {

namespace laf {
class ColorChooserUI;
}

class ComboBox;
class Component;
class Frame;
class Panel;
class ScrollPane;
class Slider;
class TextField;
class ColorSwatch;
class ColorPlane;
class SwatchGrid;

// One named set of swatch colors the chooser can show. A true-color palette
// has no fixed list: its red-by-green plane, the hex field and the channel
// sliders pick from the whole 24-bit space.
struct ColorPalette {
  enum class Type {
    SWATCHES,   // a fixed list, painted as two-cell swatches that scale with the pane
    DENSE,      // a fixed list in sixteen columns that share the pane width
    TRUE_COLOR, // a red/green plane at the current blue, with the sliders and hex field
  };

  std::string name;
  std::vector<Color> colors;
  Type type = Type::SWATCHES;
};

// A terminal color picker pane: a full-width preview with an editable hex
// field under it, one R/G/B row of a slider and a number field each, a palette
// combo and the selected palette's swatch grid or, for True Color, its
// red-by-green plane. The pane is a Panel, so a program can embed it, or use
// show_dialog/show_popup for the two usual hosts.
//
// The hex field accepts #RRGGBB and the short #RGB spelling; it always shows
// the canonical #RRGGBB form once the edit is committed (Enter or leaving the
// field). The palettes default to ANSI 16 (VGA), the xterm, Windows (Campbell)
// and Linux 16-color schemes, the xterm 88- and 256-color tables, True Color,
// Pastel and Grayscale; set_palettes replaces them.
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

  // The palettes the swatch grid offers, in combo order. The first one is
  // shown until set_palette_index asks for another.
  std::vector<ColorPalette> const& get_palettes() const;

  // Replaces the palettes and returns to the first one. An empty list falls
  // back to the built-in palettes, so the grid is never left blank.
  void set_palettes(std::vector<ColorPalette> palettes);

  std::size_t get_palette_index() const;

  // Shows another palette's swatches; an out-of-range index is ignored.
  void set_palette_index(std::size_t index);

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

  // The palette grid sits inside a viewport, which paints its own dark face;
  // install the pane's face on it so the grid's margins match the chooser.
  virtual void update_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  void update_controls();
  void update_preview();
  void on_fields_changed();
  void on_sliders_changed();
  void on_hex_changed();
  void on_palette_changed();
  void on_swatch_pressed(Color color, bool accepted);

  // The true-color plane is private to the chooser's source file; the UI
  // reaches its ChangeEvent source and reports a change through
  // on_plane_changed().
  std::shared_ptr<ComponentExtension<Component, ChangeEvent>> get_plane() const;
  void on_plane_changed();

  // Drops the grid's swatches and populates it from the current palette.
  void rebuild_swatches();

  // Holds the palette combo at the column's width: its own preferred width
  // follows the palette names, which would otherwise widen the whole pane.
  void pin_palette_width();

  // The grid's viewport paints its own face; follow the chooser's.
  void sync_palette_background();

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
  std::shared_ptr<TextField> hex_field;
  std::shared_ptr<ComboBox> palette_combo;
  std::shared_ptr<ScrollPane> palette_scroll;
  std::shared_ptr<SwatchGrid> swatch_grid;
  std::shared_ptr<ColorPlane> plane;
  std::vector<std::shared_ptr<ColorSwatch>> swatches;
  std::vector<ColorPalette> palettes;
  std::size_t palette_index = 0;

  friend class laf::ColorChooserUI;
};

}
