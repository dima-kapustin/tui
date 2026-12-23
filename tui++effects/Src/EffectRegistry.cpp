#include "EffectKit.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::effects {

namespace {

using Entry = std::pair<std::string_view, detail::EffectFactory>;

// The TTE-style effects in demo order; text_effect_names() and
// create_text_effect_plugins() both read this one table.
auto const ENTRIES = std::array<Entry, 37> { {
    { "beams", &detail::make_beams },
    { "binarypath", &detail::make_binarypath },
    { "blackhole", &detail::make_blackhole },
    { "bouncyballs", &detail::make_bouncyballs },
    { "bubbles", &detail::make_bubbles },
    { "burn", &detail::make_burn },
    { "colorshift", &detail::make_colorshift },
    { "crumble", &detail::make_crumble },
    { "decrypt", &detail::make_decrypt },
    { "errorcorrect", &detail::make_errorcorrect },
    { "expand", &detail::make_expand },
    { "fireworks", &detail::make_fireworks },
    { "highlight", &detail::make_highlight },
    { "laseretch", &detail::make_laseretch },
    { "matrix", &detail::make_matrix },
    { "middleout", &detail::make_middleout },
    { "orbittingvolley", &detail::make_orbittingvolley },
    { "overflow", &detail::make_overflow },
    { "pour", &detail::make_pour },
    { "print", &detail::make_print },
    { "rain", &detail::make_rain },
    { "randomsequence", &detail::make_randomsequence },
    { "rings", &detail::make_rings },
    { "scattered", &detail::make_scattered },
    { "slice", &detail::make_slice },
    { "slide", &detail::make_slide },
    { "smoke", &detail::make_smoke },
    { "spotlights", &detail::make_spotlights },
    { "spray", &detail::make_spray },
    { "swarm", &detail::make_swarm },
    { "sweep", &detail::make_sweep },
    { "synthgrid", &detail::make_synthgrid },
    { "thunderstorm", &detail::make_thunderstorm },
    { "unstable", &detail::make_unstable },
    { "vhstape", &detail::make_vhstape },
    { "waves", &detail::make_waves },
    { "wipe", &detail::make_wipe },
} };

}

std::vector<std::string_view> text_effect_names() {
  auto names = std::vector<std::string_view> { };
  names.reserve(ENTRIES.size());
  for (auto const &entry : ENTRIES) {
    names.push_back(entry.first);
  }
  return names;
}

std::vector<std::shared_ptr<EffectPlugin>> create_text_effect_plugins() {
  auto plugins = std::vector<std::shared_ptr<EffectPlugin>> { };
  plugins.reserve(ENTRIES.size());
  for (auto const &entry : ENTRIES) {
    plugins.push_back(std::make_shared<detail::FunctionPlugin>(std::string(entry.first), entry.second));
  }
  return plugins;
}

}
