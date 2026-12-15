#include <tui++/SignalWave.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SignalWaveUI.h>

#include <algorithm>
#include <cstddef>
#include <iterator>

namespace tui {

namespace {

// Roughly half an hour of UI updates. A strip at the slowest useful timebase
// is a few minutes wide, so anything dropped here has long scrolled out.
constexpr auto MAX_HISTORY = std::size_t { 65536 };

}

SignalWave::SignalWave() {
  set_name("signal wave");
}

void SignalWave::set_state(State new_state) {
  if (this->state == new_state) {
    return;
  }
  this->state = new_state;
  repaint();
}

void SignalWave::set_direction(Direction new_direction) {
  if (this->direction == new_direction) {
    return;
  }
  this->direction = new_direction;
  repaint();
}

void SignalWave::set_level(double new_level, double now_seconds) {
  auto const clamped = std::clamp(new_level, 0.0, 1.0);
  if (clamped == this->level and now_seconds == this->phase_time) {
    return;
  }
  if (now_seconds < this->phase_time) {
    this->history.clear();
  }
  this->level = clamped;
  this->phase_time = now_seconds;
  if (this->history.empty() or now_seconds > this->history.back().first) {
    this->history.emplace_back(now_seconds, clamped);
    if (this->history.size() > MAX_HISTORY) {
      this->history.pop_front();
    }
  } else {
    // The same instant reported again: keep one sample per time.
    this->history.back().second = clamped;
  }
  repaint();
}

double SignalWave::get_level_at(double seconds) const {
  if (this->history.empty()) {
    return 0;
  }
  auto const it = std::upper_bound(
      this->history.begin(), this->history.end(), seconds,
      [](double time, auto const &sample) { return time < sample.first; });
  if (it == this->history.begin()) {
    return 0;
  }
  return std::prev(it)->second;
}

std::shared_ptr<laf::ComponentUI> SignalWave::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
