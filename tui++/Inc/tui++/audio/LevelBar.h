#pragma once

#include <tui++/Component.h>
#include <tui++/Orientation.h>

#include <memory>

namespace tui {

namespace laf {
class LevelBarUI;
}

// A filled bar for a 0..1 level, horizontal or vertical. The component keeps
// the level; the UI owns the track and fill colors ("LevelBar.TrackColor",
// "LevelBar.LevelColor"). The vertical bar fills from the bottom up, the
// horizontal one from the left.
//
// The bar is a meter, not a control: a program sets the level from a
// Microphone, an AudioPlayer or any other source. For an adjustable value use
// Slider, which supports both orientations too.
class LevelBar : public Component {
  using base = Component;

public:
  explicit LevelBar(Orientation orientation = Orientation::HORIZONTAL);

  std::shared_ptr<laf::LevelBarUI> get_ui() const;

  void set_orientation(Orientation orientation);
  Orientation get_orientation() const {
    return this->axis;
  }

  // Clamped to 0..1; repaint happens only when the filled cell or pixel
  // extent changes, so a 30 Hz meter does not repaint the same state.
  void set_level(double level);
  double get_level() const { return this->level; }

protected:
  void init() override;

  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  int fill_extent(double level) const;
  void update_preferred_size();

  Orientation axis;
  double level = 0;
};

}
