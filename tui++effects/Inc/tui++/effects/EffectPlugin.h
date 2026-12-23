#pragma once

#include <tui++/effects/Easing.h>

#include <any>
#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

class Component;

}

namespace tui::effects {

// One running effect: EffectManager calls apply() on each frame with the
// eased progress, then finish() once the duration passed or the effect is
// cancelled. An effect changes its targets in place and leaves them in a
// settled state in finish().
class Effect {
public:
  virtual ~Effect() = default;

  // Sets the targets to the frame for `progress`. The value is the eased
  // 0..1 progress from the request; BACK, ELASTIC and BOUNCE curves may
  // briefly step outside that range.
  virtual void apply(double progress) = 0;

  // Ends the effect: completed is true when the duration finished and false
  // when another effect on the same target or stop() cancelled it. Restores
  // or settles the targets' content.
  virtual void finish(bool completed) = 0;
};

// What an effect is asked to animate:
//   - effect names the plugin that creates the Effect,
//   - targets are the components the effect changes (the manager drops the
//     ones that are not showing),
//   - duration is the wall-clock length; zero applies the end state at once,
//   - from and to are the effect's own start and end values (the fade plugin
//     uses them as opacities; cell effects work on the 0..1 progress),
//   - easing shapes the progress before each apply,
//   - settings carries the plugin's typed options (e.g. WipeOptions) and is
//     copied into the effect when the plugin creates it.
struct EffectRequest {
  std::string effect;
  std::vector<std::shared_ptr<Component>> targets;
  std::chrono::milliseconds duration { 600 };
  double from = 0.0;
  double to = 1.0;
  Easing easing = Easing::LINEAR;
  std::any settings;
};

// Turns one EffectRequest into a running Effect. The first plugin registered
// with EffectManager that handles the requested name owns it.
class EffectPlugin {
public:
  virtual ~EffectPlugin() = default;

  // Whether this plugin owns effects named `name`.
  virtual bool handles(std::string_view name) const = 0;

  // Creates the effect for `request`; null declines it (e.g. the targets do
  // not carry the type the plugin animates).
  virtual std::unique_ptr<Effect> create(EffectRequest const &request) const = 0;
};

}
