#pragma once

namespace tui::effects {

// The curve that shapes a running effect's progress:
//   - LINEAR keeps the clock's progress unchanged,
//   - *_IN starts slow, *_OUT starts fast, *_IN_OUT does both,
//   - BACK, ELASTIC and BOUNCE overshoot and settle, so eased progress may
//     briefly leave the 0..1 range.
enum class Easing {
  LINEAR,
  SINE_IN,
  SINE_OUT,
  SINE_IN_OUT,
  QUAD_IN,
  QUAD_OUT,
  QUAD_IN_OUT,
  CUBIC_IN,
  CUBIC_OUT,
  CUBIC_IN_OUT,
  QUART_IN,
  QUART_OUT,
  QUART_IN_OUT,
  QUINT_IN,
  QUINT_OUT,
  QUINT_IN_OUT,
  EXPO_IN,
  EXPO_OUT,
  EXPO_IN_OUT,
  CIRC_IN,
  CIRC_OUT,
  CIRC_IN_OUT,
  BACK_IN,
  BACK_OUT,
  BACK_IN_OUT,
  ELASTIC_IN,
  ELASTIC_OUT,
  ELASTIC_IN_OUT,
  BOUNCE_IN,
  BOUNCE_OUT,
  BOUNCE_IN_OUT,
};

// Maps linear progress to the eased progress using the Penner equations.
double ease(Easing easing, double progress);

}
