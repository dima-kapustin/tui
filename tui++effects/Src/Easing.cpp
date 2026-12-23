#include <tui++/effects/Easing.h>

#include <cmath>

namespace tui::effects {

namespace {

constexpr auto PI = 3.14159265358979323846;
constexpr auto C1 = 1.70158;
constexpr auto C2 = C1 * 1.525;
constexpr auto C3 = C1 + 1.0;
constexpr auto C4 = 2.0 * PI / 3.0;
constexpr auto C5 = 2.0 * PI / 4.5;

double bounce_out(double t) {
  constexpr auto N1 = 7.5625;
  constexpr auto D1 = 2.75;
  if (t < 1.0 / D1) {
    return N1 * t * t;
  }
  if (t < 2.0 / D1) {
    t -= 1.5 / D1;
    return N1 * t * t + 0.75;
  }
  if (t < 2.5 / D1) {
    t -= 2.25 / D1;
    return N1 * t * t + 0.9375;
  }
  t -= 2.625 / D1;
  return N1 * t * t + 0.984375;
}

}

double ease(Easing easing, double t) {
  switch (easing) {
  case Easing::LINEAR:
    return t;
  case Easing::SINE_IN:
    return 1.0 - std::cos(t * PI / 2.0);
  case Easing::SINE_OUT:
    return std::sin(t * PI / 2.0);
  case Easing::SINE_IN_OUT:
    return -(std::cos(PI * t) - 1.0) / 2.0;
  case Easing::QUAD_IN:
    return t * t;
  case Easing::QUAD_OUT:
    return 1.0 - (1.0 - t) * (1.0 - t);
  case Easing::QUAD_IN_OUT:
    return t < 0.5 ? 2.0 * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
  case Easing::CUBIC_IN:
    return t * t * t;
  case Easing::CUBIC_OUT:
    return 1.0 - std::pow(1.0 - t, 3.0);
  case Easing::CUBIC_IN_OUT:
    return t < 0.5 ? 4.0 * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
  case Easing::QUART_IN:
    return t * t * t * t;
  case Easing::QUART_OUT:
    return 1.0 - std::pow(1.0 - t, 4.0);
  case Easing::QUART_IN_OUT:
    return t < 0.5 ? 8.0 * t * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 4.0) / 2.0;
  case Easing::QUINT_IN:
    return t * t * t * t * t;
  case Easing::QUINT_OUT:
    return 1.0 - std::pow(1.0 - t, 5.0);
  case Easing::QUINT_IN_OUT:
    return t < 0.5 ? 16.0 * t * t * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 5.0) / 2.0;
  case Easing::EXPO_IN:
    return t == 0.0 ? 0.0 : std::pow(2.0, 10.0 * t - 10.0);
  case Easing::EXPO_OUT:
    return t == 1.0 ? 1.0 : 1.0 - std::pow(2.0, -10.0 * t);
  case Easing::EXPO_IN_OUT:
    if (t == 0.0 or t == 1.0) {
      return t;
    }
    return t < 0.5 ? std::pow(2.0, 20.0 * t - 10.0) / 2.0 : (2.0 - std::pow(2.0, -20.0 * t + 10.0)) / 2.0;
  case Easing::CIRC_IN:
    return 1.0 - std::sqrt(1.0 - t * t);
  case Easing::CIRC_OUT:
    return std::sqrt(1.0 - std::pow(t - 1.0, 2.0));
  case Easing::CIRC_IN_OUT:
    return t < 0.5 ? (1.0 - std::sqrt(1.0 - std::pow(2.0 * t, 2.0))) / 2.0
                   : (std::sqrt(1.0 - std::pow(-2.0 * t + 2.0, 2.0)) + 1.0) / 2.0;
  case Easing::BACK_IN:
    return C3 * t * t * t - C1 * t * t;
  case Easing::BACK_OUT:
    return 1.0 + C3 * std::pow(t - 1.0, 3.0) + C1 * std::pow(t - 1.0, 2.0);
  case Easing::BACK_IN_OUT:
    return t < 0.5 ? (std::pow(2.0 * t, 2.0) * ((C2 + 1.0) * 2.0 * t - C2)) / 2.0
                   : (std::pow(2.0 * t - 2.0, 2.0) * ((C2 + 1.0) * (t * 2.0 - 2.0) + C2) + 2.0) / 2.0;
  case Easing::ELASTIC_IN:
    if (t == 0.0 or t == 1.0) {
      return t;
    }
    return -std::pow(2.0, 10.0 * t - 10.0) * std::sin((t * 10.0 - 10.75) * C4);
  case Easing::ELASTIC_OUT:
    if (t == 0.0 or t == 1.0) {
      return t;
    }
    return std::pow(2.0, -10.0 * t) * std::sin((t * 10.0 - 0.75) * C4) + 1.0;
  case Easing::ELASTIC_IN_OUT:
    if (t == 0.0 or t == 1.0) {
      return t;
    }
    return t < 0.5 ? -(std::pow(2.0, 20.0 * t - 10.0) * std::sin((20.0 * t - 11.125) * C5)) / 2.0
                   : (std::pow(2.0, -20.0 * t + 10.0) * std::sin((20.0 * t - 11.125) * C5)) / 2.0 + 1.0;
  case Easing::BOUNCE_IN:
    return 1.0 - bounce_out(1.0 - t);
  case Easing::BOUNCE_OUT:
    return bounce_out(t);
  case Easing::BOUNCE_IN_OUT:
    return t < 0.5 ? (1.0 - bounce_out(1.0 - 2.0 * t)) / 2.0 : (1.0 + bounce_out(2.0 * t - 1.0)) / 2.0;
  }
  return t;
}

}
