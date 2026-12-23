#pragma once

#include <tui++/effects/Easing.h>
#include <tui++/effects/EffectPlugin.h>
#include <tui++/Timer.h>

#include <chrono>
#include <cstddef>
#include <memory>
#include <vector>

namespace tui {
class Component;
}

namespace tui::effects {

// Runs the registered effects: run() starts one, a 16 ms timer advances every
// active effect from the steady clock and ends it at the request's duration,
// and a new effect on a target cancels the effect already running on it.
class EffectManager {
public:
  using Clock = std::chrono::steady_clock;

  // The process-wide manager the demo registers its plugins on.
  static inline std::shared_ptr<EffectManager> single = std::make_shared<EffectManager>();

  EffectManager();
  ~EffectManager();

  // Registers `plugin`; the first registered plugin that handles an effect
  // name owns it. Registering the same plugin twice is a no-op.
  void add_plugin(std::shared_ptr<EffectPlugin> plugin);

  // Starts `request`. Only the targets that are showing are passed to the
  // effect; an effect already running on any of them is cancelled first. The
  // manager applies progress 0 at once and returns false when no plugin
  // handles request.effect, no target is showing, or the plugin declines the
  // request. A zero duration applies the end state and finishes immediately.
  bool run(EffectRequest request);

  // Cancels the effects running on `target` with finish(false) and repaints
  // it.
  void stop(Component const *target);

  // Cancels every running effect.
  void stop_all();

  bool is_running() const {
    return not this->running.empty();
  }

  bool is_running(Component const *target) const;

private:
  struct RunningEffect {
    EffectRequest request;
    std::unique_ptr<Effect> effect;
    Clock::time_point started;
  };

  std::vector<std::shared_ptr<EffectPlugin>> plugins;
  std::vector<RunningEffect> running;
  Timer timer;

  void tick();
  void cancel(std::size_t index);
};

}
