#pragma once

#include <tui++/Component.h>

#include <deque>
#include <utility>

namespace tui {

namespace laf {
class SignalWaveUI;
}

// A bar waveform of the input level: every set_level sample extends the strip
// from the left, and once it fills the strip the oldest bars scroll off. The
// component keeps the level history and the state; the UI owns the geometry,
// the timebase and the colors (see SignalWaveUI and SixelSignalWaveUI).
//
//   - set_level(level, now_seconds) clamps the level to 0..1 and records it at
//     `now`; the UIs draw the history at SignalWave.ScrollSpeed dots per
//     second, so the waveform needs no timer of its own and a paint is a pure
//     function of the stored samples.
//   - The strip starts empty: the more samples arrive, the longer the bars.
//     Time going backwards (a new call or recording) starts a new strip.
//   - Direction picks where the first bars sit: LEFT_TO_RIGHT grows from the
//     left edge, RIGHT_TO_LEFT starts at the right edge, shifts the earlier
//     bars left and adds the new bar on the right. Once the strip is full, old
//     bars are clipped at the left edge and the newest stay on the right.
//   - State only picks the color: LIVE for a running meter, MUTED for the
//     muted trace, IDLE for the inactive trace. Silence is not a state; a zero
//     level is the baseline dot in the LIVE color.
//   - Place it in a slot that gives it width (a BorderLayout center or north);
//     the preferred height is the UI's one braille text row (five in the cell
//     fallback) or three sixel cells.
class SignalWave: public Component {
  using base = Component;

public:
  enum class State { IDLE, LIVE, MUTED };
  enum class Direction { LEFT_TO_RIGHT, RIGHT_TO_LEFT };

  SignalWave();

  void set_state(State state);
  State get_state() const { return this->state; }

  void set_direction(Direction direction);
  Direction get_direction() const { return this->direction; }

  void set_level(double level, double now_seconds);
  double get_level() const { return this->level; }
  double get_phase_time() const { return this->phase_time; }

  // The level recorded at `seconds`, held from the newest sample at or before
  // it; 0 when the history is empty or has been reset.
  double get_level_at(double seconds) const;

protected:
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  State state = State::IDLE;
  Direction direction = Direction::LEFT_TO_RIGHT;
  double level = 0;
  double phase_time = 0;
  // One sample per set_level call with advancing time, bounded so a long call
  // cannot grow without limit; samples older than the strip window are
  // dropped first.
  std::deque<std::pair<double, double>> history;
};

}
