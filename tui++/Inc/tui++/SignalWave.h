#pragma once

#include <tui++/Component.h>

namespace tui {

namespace laf {
class SignalWaveUI;
}

// A dense sine wave whose amplitude is the input level and whose crests scroll
// to the right with time. The component keeps the level and the state; the UI
// owns the geometry and the colors (see SignalWaveUI and SixelSignalWaveUI).
//
//   - set_level(level, now_seconds) clamps the level to 0..1; the amplitude is
//     that fraction of the strip's half-height and `now` advances the crests.
//     The app drives both from its timer, so the wave needs no timer of its
//     own and a paint is a pure function of the two values.
//   - State only picks the color: LIVE for a running meter, MUTED for the
//     muted line, IDLE for the inactive line. Silence is not a state; a zero
//     level is the flat line in the LIVE color.
//   - Place it in a slot that gives it width (a BorderLayout center or north);
//     the preferred height is the UI's three text rows / three sixel cells.
class SignalWave: public Component {
  using base = Component;

public:
  enum class State { IDLE, LIVE, MUTED };

  SignalWave();

  void set_state(State state);
  State get_state() const { return this->state; }

  void set_level(double level, double now_seconds);
  double get_level() const { return this->level; }
  double get_phase_time() const { return this->phase_time; }

protected:
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  State state = State::IDLE;
  double level = 0;
  double phase_time = 0;
};

}
