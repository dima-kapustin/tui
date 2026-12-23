#include <tui++/effects/Plugins.h>

#include <tui++/Component.h>

#include <algorithm>
#include <utility>

namespace tui::effects {

namespace {

class FadeEffect final: public Effect {
  std::vector<std::shared_ptr<Component>> targets;
  double from;
  double to;

public:
  FadeEffect(std::vector<std::shared_ptr<Component>> targets, double from, double to) :
      targets(std::move(targets)), from(from), to(to) {
  }

  void apply(double progress) override {
    auto const value = std::clamp(this->from + (this->to - this->from) * progress, 0.0, 1.0);
    for (auto const &target : this->targets) {
      target->set_opacity(value);
    }
  }

  void finish(bool completed) override {
    if (not completed) {
      this->apply(0.0);
    }
  }
};

class CrossFadeEffect final: public Effect {
  std::shared_ptr<Component> outgoing;
  std::shared_ptr<Component> incoming;

public:
  CrossFadeEffect(std::shared_ptr<Component> outgoing, std::shared_ptr<Component> incoming) :
      outgoing(std::move(outgoing)), incoming(std::move(incoming)) {
  }

  void apply(double progress) override {
    auto const value = std::clamp(progress, 0.0, 1.0);
    // The outgoing layer stays opaque: the incoming layer fades over it, so
    // the result resolves from the old content to the new without dipping
    // through whatever is beneath them.
    this->outgoing->set_opacity(1.0);
    this->incoming->set_opacity(value);
  }

  void finish(bool completed) override {
    if (not completed) {
      this->apply(0.0);
    }
  }
};

class FadePlugin final: public EffectPlugin {
public:
  bool handles(std::string_view name) const override {
    return name == "fade";
  }

  std::unique_ptr<Effect> create(EffectRequest const &request) const override {
    if (request.targets.empty()) {
      return nullptr;
    }
    return std::make_unique<FadeEffect>(request.targets, request.from, request.to);
  }
};

class CrossFadePlugin final: public EffectPlugin {
public:
  bool handles(std::string_view name) const override {
    return name == "cross-fade";
  }

  std::unique_ptr<Effect> create(EffectRequest const &request) const override {
    if (request.targets.size() < 2) {
      return nullptr;
    }
    return std::make_unique<CrossFadeEffect>(request.targets[0], request.targets[1]);
  }
};

}

std::shared_ptr<EffectPlugin> create_fade_plugin() {
  return std::make_shared<FadePlugin>();
}

std::shared_ptr<EffectPlugin> create_cross_fade_plugin() {
  return std::make_shared<CrossFadePlugin>();
}

}
