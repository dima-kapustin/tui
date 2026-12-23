#pragma once

#include <tui++/effects/CellGrid.h>
#include <tui++/effects/EffectPlugin.h>
#include <tui++/effects/GlyphRamp.h>
#include <tui++/effects/Order.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace tui::effects {

// Options shared by the TTE-style cell effects: `order` is the sweep
// direction or traversal order where the effect uses one, and `seed` makes
// the effect's randomized choices repeatable.
struct CellEffectOptions {
  Order order = Order::LEFT_TO_RIGHT;
  std::uint64_t seed = 0;
};

// Options for the wipe effect: a sweep front travels over the cells in
// `order` and reveals each one as it passes. `edge` is the fraction of the
// effect the front spans and the rest of the time goes to its travel; the
// front itself draws `ramp` glyphs in the cell's final colors.
struct WipeOptions {
  Order order = Order::LEFT_TO_RIGHT;
  double edge = 0.25;
  GlyphRamp ramp = GlyphRamp::shades();
  std::uint64_t seed = 0;
};

// Options for the sweep effect: the first half reveals the text in
// `reveal_color` travelling in `first_order` (the front shows `ramp`), the
// second half recolours every cell to its final foreground travelling in
// `second_order`.
struct SweepOptions {
  Order first_order = Order::LEFT_TO_RIGHT;
  Order second_order = Order::LEFT_TO_RIGHT;
  double edge = 0.25;
  Color reveal_color { 160, 160, 160 };
  GlyphRamp ramp = GlyphRamp::shades();
  std::uint64_t seed = 0;
};

// Options for the decrypt effect: the first phase types the text in as cipher
// cells in `order` (the typing front shows `typing_ramp`), the second settles
// each cell back to its final glyph in `order`. Unsettled cells show a
// `cipher_symbols` glyph in a `cipher_colors` color, re-picked on every
// frame; an empty cipher_colors keeps the cell's final foreground.
struct DecryptOptions {
  Order order = Order::LEFT_TO_RIGHT;
  std::vector<Char> cipher_symbols = { '#', '$', '%', '&', '@', '*', '+', '=', '-', ':', ';', '?', '!', '<', '>' };
  std::vector<Color> cipher_colors = { Color { 0, 220, 90 }, Color { 0, 180, 220 }, Color { 220, 200, 0 } };
  GlyphRamp typing_ramp = GlyphRamp::shades();
  std::uint64_t seed = 0;
};

// The built-in plugin factories:
//   - "fade": animates every target component's opacity from request.from to
//     request.to; finish(false) returns it to request.from,
//   - "cross-fade": keeps targets[0] opaque and fades targets[1] from 0 to 1
//     over it (targets[1] must stack above targets[0]); finish(false) hides
//     targets[1] again,
//   - "wipe", "sweep", "decrypt": animate the TextEffectView targets' grids
//     using WipeOptions, SweepOptions and DecryptOptions from request.settings;
//     create_text_effect_plugins() also returns these three among the TTE-style
//     cell effects.
std::shared_ptr<EffectPlugin> create_fade_plugin();
std::shared_ptr<EffectPlugin> create_cross_fade_plugin();
std::shared_ptr<EffectPlugin> create_wipe_plugin();
std::shared_ptr<EffectPlugin> create_sweep_plugin();
std::shared_ptr<EffectPlugin> create_decrypt_plugin();

// The names of the TTE-style cell effects, in demo order: beams, binarypath,
// blackhole, bouncyballs, bubbles, burn, colorshift, crumble, decrypt,
// errorcorrect, expand, fireworks, highlight, laseretch, matrix, middleout,
// orbittingvolley, overflow, pour, print, rain, randomsequence, rings,
// scattered, slice, slide, smoke, spotlights, spray, swarm, sweep, synthgrid,
// thunderstorm, unstable, vhstape, waves and wipe.
std::vector<std::string_view> text_effect_names();

// A plugin for every name in text_effect_names().
std::vector<std::shared_ptr<EffectPlugin>> create_text_effect_plugins();

}
