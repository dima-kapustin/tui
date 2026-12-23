#include <tui++/effects/EffectManager.h>

#include <tui++/Component.h>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace tui::effects {

namespace {

void repaint_targets(std::vector<std::shared_ptr<Component>> const &targets) {
  for (auto const &target : targets) {
    target->repaint();
  }
}

bool shares_target(std::vector<std::shared_ptr<Component>> const &left, std::vector<std::shared_ptr<Component>> const &right) {
  return std::any_of(left.begin(), left.end(), [&right](auto const &target) {
    return std::find(right.begin(), right.end(), target) != right.end();
  });
}

}

EffectManager::EffectManager() :
    timer(std::chrono::milliseconds { 16 }, [this] {
      tick();
    }) {
}

EffectManager::~EffectManager() {
  this->timer.stop();
  this->running.clear();
}

void EffectManager::add_plugin(std::shared_ptr<EffectPlugin> plugin) {
  if (not plugin or std::find(this->plugins.begin(), this->plugins.end(), plugin) != this->plugins.end()) {
    return;
  }
  this->plugins.push_back(std::move(plugin));
}

bool EffectManager::run(EffectRequest request) {
  request.targets.erase(
      std::remove_if(request.targets.begin(), request.targets.end(), [](auto const &target) {
        return not target or not target->is_showing();
      }),
      request.targets.end());
  if (request.targets.empty()) {
    return false;
  }

  auto plugin = std::find_if(this->plugins.begin(), this->plugins.end(), [&request](auto const &entry) {
    return entry and entry->handles(request.effect);
  });
  if (plugin == this->plugins.end()) {
    return false;
  }

  // Cancel what already runs on these targets before the plugin creates the
  // new effect: the old effect's finish() settles the targets, and an effect
  // that snapshots their content at creation must see the settled state.
  for (auto i = this->running.size(); i-- > 0;) {
    if (shares_target(this->running[i].request.targets, request.targets)) {
      cancel(i);
    }
  }
  auto effect = (*plugin)->create(request);
  if (not effect) {
    return false;
  }

  effect->apply(0.0);
  repaint_targets(request.targets);
  if (request.duration <= std::chrono::milliseconds::zero()) {
    effect->apply(1.0);
    effect->finish(true);
    repaint_targets(request.targets);
    return true;
  }

  this->running.push_back(RunningEffect { std::move(request), std::move(effect), Clock::now() });
  if (not this->timer.is_running()) {
    this->timer.start();
  }
  return true;
}

void EffectManager::stop(Component const *target) {
  if (not target) {
    return;
  }
  for (auto i = this->running.size(); i-- > 0;) {
    auto const &targets = this->running[i].request.targets;
    auto const hit = std::any_of(targets.begin(), targets.end(), [target](auto const &entry) {
      return entry.get() == target;
    });
    if (hit) {
      cancel(i);
    }
  }
}

void EffectManager::stop_all() {
  while (not this->running.empty()) {
    cancel(this->running.size() - 1);
  }
}

bool EffectManager::is_running(Component const *target) const {
  return std::any_of(this->running.begin(), this->running.end(), [target](auto const &entry) {
    return std::any_of(entry.request.targets.begin(), entry.request.targets.end(), [target](auto const &candidate) {
      return candidate.get() == target;
    });
  });
}

void EffectManager::cancel(std::size_t index) {
  auto entry = std::move(this->running[index]);
  this->running.erase(this->running.begin() + std::ptrdiff_t(index));
  if (entry.effect) {
    entry.effect->finish(false);
  }
  repaint_targets(entry.request.targets);
  if (this->running.empty()) {
    this->timer.stop();
  }
}

void EffectManager::tick() {
  auto const now = Clock::now();
  // Move the active effects aside while they are driven: a frame's repaint
  // or a listener it fires may start or stop another effect, and the list
  // being iterated must stay stable.
  auto active = std::exchange(this->running, { });
  auto keep = std::vector<RunningEffect> { };
  for (auto &entry : active) {
    auto const elapsed = std::chrono::duration<double>(now - entry.started).count();
    auto const duration = std::chrono::duration<double>(entry.request.duration).count();
    auto const linear = duration > 0.0 ? std::clamp(elapsed / duration, 0.0, 1.0) : 1.0;
    entry.effect->apply(ease(entry.request.easing, linear));
    repaint_targets(entry.request.targets);
    if (linear >= 1.0) {
      entry.effect->finish(true);
      repaint_targets(entry.request.targets);
    } else {
      keep.push_back(std::move(entry));
    }
  }
  // Effects started during this pass are already in `running`; the still
  // running ones join them.
  for (auto &entry : keep) {
    this->running.push_back(std::move(entry));
  }
  if (this->running.empty()) {
    this->timer.stop();
  }
}

}
