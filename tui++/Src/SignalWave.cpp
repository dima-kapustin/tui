#include <tui++/SignalWave.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SignalWaveUI.h>

#include <algorithm>

namespace tui {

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

void SignalWave::set_level(double new_level, double now_seconds) {
  auto const clamped = std::clamp(new_level, 0.0, 1.0);
  if (clamped == this->level and now_seconds == this->phase_time) {
    return;
  }
  this->level = clamped;
  this->phase_time = now_seconds;
  repaint();
}

std::shared_ptr<laf::ComponentUI> SignalWave::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
