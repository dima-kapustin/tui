// Exercises the component opacity plugins: fade drives every target's opacity
// from request.from to request.to, cross-fade keeps the outgoing target opaque
// and fades the incoming one over it, and cancellation returns to the start.
#include <tui++/Panel.h>
#include <tui++/effects/Plugins.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;
using namespace tui::effects;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

bool near(double value, double expected) {
  return std::abs(value - expected) < 1e-9;
}

}

void test_ComponentPlugins() {
  std::fprintf(stderr, "test_ComponentPlugins: fade and cross-fade opacity\n");

  auto const fade = create_fade_plugin();
  CHECK(fade->handles("fade"));
  CHECK(not fade->handles("cross-fade"));

  auto target = make_component<Panel>();
  EffectRequest fade_request;
  fade_request.effect = "fade";
  fade_request.targets.push_back(target);
  fade_request.from = 1.0;
  fade_request.to = 0.0;
  auto fade_effect = fade->create(fade_request);
  CHECK(fade_effect);

  fade_effect->apply(0.0);
  CHECK(near(target->get_opacity(), 1.0));
  fade_effect->apply(0.5);
  CHECK(near(target->get_opacity(), 0.5));
  fade_effect->apply(1.0);
  CHECK(near(target->get_opacity(), 0.0));
  fade_effect->finish(true);
  CHECK(near(target->get_opacity(), 0.0));

  // Cancelling returns the target to the request's start value.
  fade_effect->apply(0.25);
  CHECK(near(target->get_opacity(), 0.75));
  fade_effect->finish(false);
  CHECK(near(target->get_opacity(), 1.0));

  auto const cross_fade = create_cross_fade_plugin();
  CHECK(cross_fade->handles("cross-fade"));
  CHECK(not cross_fade->handles("fade"));

  auto outgoing = make_component<Panel>();
  auto incoming = make_component<Panel>();
  EffectRequest cross_request;
  cross_request.effect = "cross-fade";
  cross_request.targets.push_back(outgoing);
  CHECK(not cross_fade->create(cross_request));
  cross_request.targets.push_back(incoming);
  auto cross_effect = cross_fade->create(cross_request);
  CHECK(cross_effect);

  cross_effect->apply(0.0);
  CHECK(near(outgoing->get_opacity(), 1.0));
  CHECK(near(incoming->get_opacity(), 0.0));
  cross_effect->apply(0.5);
  CHECK(near(outgoing->get_opacity(), 1.0));
  CHECK(near(incoming->get_opacity(), 0.5));
  cross_effect->apply(1.0);
  CHECK(near(outgoing->get_opacity(), 1.0));
  CHECK(near(incoming->get_opacity(), 1.0));
  cross_effect->finish(true);
  CHECK(near(incoming->get_opacity(), 1.0));

  cross_effect->apply(0.25);
  CHECK(near(incoming->get_opacity(), 0.25));
  cross_effect->finish(false);
  CHECK(near(outgoing->get_opacity(), 1.0));
  CHECK(near(incoming->get_opacity(), 0.0));
}
