#pragma once

#include <tui++/effects/CellGrid.h>
#include <tui++/effects/Easing.h>
#include <tui++/effects/EffectPlugin.h>
#include <tui++/effects/Order.h>
#include <tui++/effects/Plugins.h>
#include <tui++/effects/TextEffectView.h>

#include <algorithm>
#include <any>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::effects::detail {

// The state shared by the cell effects: every TextEffectView target with the
// grid it showed when the effect started. Each frame rewrites the view's grid
// from that final grid; finish() restores it exactly.
class TextGridEffect: public Effect {
public:
  explicit TextGridEffect(EffectRequest const &request);

  bool empty() const {
    return this->targets.empty();
  }

  void finish(bool completed) override;

protected:
  struct Target {
    std::shared_ptr<TextEffectView> view;
    CellGrid final_grid;
  };

  std::vector<Target> targets;
};

// Reads the effect's own options struct, or fills the fields it shares with
// CellEffectOptions when the request carries the shared struct instead.
template<typename Options>
Options effect_options(EffectRequest const &request) {
  if (auto const *options = std::any_cast<Options>(&request.settings)) {
    return *options;
  }
  auto result = Options { };
  if (auto const *shared = std::any_cast<CellEffectOptions>(&request.settings)) {
    if constexpr (requires(Options &options) { options.order = shared->order; }) {
      result.order = shared->order;
    }
    if constexpr (requires(Options &options) { options.first_order = shared->order; }) {
      result.first_order = shared->order;
    }
    if constexpr (requires(Options &options) { options.second_order = shared->order; }) {
      result.second_order = shared->order;
    }
    if constexpr (requires(Options &options) { options.seed = shared->seed; }) {
      result.seed = shared->seed;
    }
  }
  return result;
}

using EffectFactory = std::unique_ptr<Effect> (*)(EffectRequest const &request);

class FunctionPlugin final: public EffectPlugin {
public:
  FunctionPlugin(std::string name, EffectFactory factory) :
      name(std::move(name)), factory(factory) {
  }

  bool handles(std::string_view candidate) const override {
    return candidate == this->name;
  }

  std::unique_ptr<Effect> create(EffectRequest const &request) const override {
    return this->factory ? this->factory(request) : nullptr;
  }

private:
  std::string name;
  EffectFactory factory;
};

inline double clamp01(double value) {
  return std::clamp(value, 0.0, 1.0);
}

inline double lerp(double from, double to, double t) {
  return from + (to - from) * t;
}

// The fraction of `progress` inside [start, end], clamped to 0..1.
inline double segment(double progress, double start, double end) {
  if (end <= start) {
    return progress >= end ? 1.0 : 0.0;
  }
  return clamp01((progress - start) / (end - start));
}

Color mix_color(Color const &from, Color const &to, double amount);
Color adjust_brightness(Color const &color, double factor);
Color gradient_color(std::vector<Color> const &stops, double t);

// Cycles through the hue wheel: 0 is red, 1/3 green, 2/3 blue.
Color hue_color(double hue);

// A deterministic value in [0, 1) for one cell and salt; `seed` keeps an
// effect's random choices repeatable.
double noise(int column, int row, std::uint64_t salt, std::uint64_t seed);

struct GridCell {
  int column = 0;
  int row = 0;
  EffectCell cell;
};

// The non-empty cells of `grid` in row-major order.
std::vector<GridCell> collect_cells(CellGrid const &grid);

// A deterministic permutation of 0..count-1.
std::vector<std::size_t> shuffled_indices(std::size_t count, std::uint64_t seed);

void put_cell(CellGrid &grid, int column, int row, EffectCell const &cell);
void put_glyph(CellGrid &grid, int column, int row, Char glyph, std::optional<Color> foreground, std::optional<Color> background = std::nullopt);

inline int rounded(double value) {
  return int(std::lround(value));
}

// Fills every non-empty cell with a single glyph and color, keeping the
// cell's background.
void put_uniform(CellGrid &grid, CellGrid const &final_grid, Char glyph, Color const &color);

}

namespace tui::effects::detail {

std::unique_ptr<Effect> make_beams(EffectRequest const &request);
std::unique_ptr<Effect> make_binarypath(EffectRequest const &request);
std::unique_ptr<Effect> make_blackhole(EffectRequest const &request);
std::unique_ptr<Effect> make_bouncyballs(EffectRequest const &request);
std::unique_ptr<Effect> make_bubbles(EffectRequest const &request);
std::unique_ptr<Effect> make_burn(EffectRequest const &request);
std::unique_ptr<Effect> make_colorshift(EffectRequest const &request);
std::unique_ptr<Effect> make_crumble(EffectRequest const &request);
std::unique_ptr<Effect> make_decrypt(EffectRequest const &request);
std::unique_ptr<Effect> make_errorcorrect(EffectRequest const &request);
std::unique_ptr<Effect> make_expand(EffectRequest const &request);
std::unique_ptr<Effect> make_fireworks(EffectRequest const &request);
std::unique_ptr<Effect> make_highlight(EffectRequest const &request);
std::unique_ptr<Effect> make_laseretch(EffectRequest const &request);
std::unique_ptr<Effect> make_matrix(EffectRequest const &request);
std::unique_ptr<Effect> make_middleout(EffectRequest const &request);
std::unique_ptr<Effect> make_orbittingvolley(EffectRequest const &request);
std::unique_ptr<Effect> make_overflow(EffectRequest const &request);
std::unique_ptr<Effect> make_pour(EffectRequest const &request);
std::unique_ptr<Effect> make_print(EffectRequest const &request);
std::unique_ptr<Effect> make_rain(EffectRequest const &request);
std::unique_ptr<Effect> make_randomsequence(EffectRequest const &request);
std::unique_ptr<Effect> make_rings(EffectRequest const &request);
std::unique_ptr<Effect> make_scattered(EffectRequest const &request);
std::unique_ptr<Effect> make_slice(EffectRequest const &request);
std::unique_ptr<Effect> make_slide(EffectRequest const &request);
std::unique_ptr<Effect> make_smoke(EffectRequest const &request);
std::unique_ptr<Effect> make_spotlights(EffectRequest const &request);
std::unique_ptr<Effect> make_spray(EffectRequest const &request);
std::unique_ptr<Effect> make_swarm(EffectRequest const &request);
std::unique_ptr<Effect> make_sweep(EffectRequest const &request);
std::unique_ptr<Effect> make_synthgrid(EffectRequest const &request);
std::unique_ptr<Effect> make_thunderstorm(EffectRequest const &request);
std::unique_ptr<Effect> make_unstable(EffectRequest const &request);
std::unique_ptr<Effect> make_vhstape(EffectRequest const &request);
std::unique_ptr<Effect> make_waves(EffectRequest const &request);
std::unique_ptr<Effect> make_wipe(EffectRequest const &request);

}
