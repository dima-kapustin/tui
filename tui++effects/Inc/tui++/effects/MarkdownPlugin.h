#pragma once

#include <tui++/markdown/BlockPlugin.h>

#include <memory>

namespace tui::effects {

// A MarkdownView block plugin for the TTE-style effects: it claims fenced
// blocks whose first info word is "effect" and renders the fence body as a
// TextEffectView animated by the named effect.
//
//   ```effect matrix order=center_out duration=1600 seed=7
//   T U I + +   E F F E C T S
//   opacity, colour and noise
//   ```
//
//   - the first positional token after "effect" is the TTE effect name (one of
//     text_effect_names()); an unknown name or an empty body leaves the block
//     as a code fence,
//   - order=<name> selects the sweep order (default left_to_right),
//   - duration=<milliseconds> sets the animation length (default 1200),
//   - seed=<number> sets the effect's deterministic seed (default 0).
//
// The effect plays when the block's view is painted and stops when
// MarkdownView removes the view from its render window. The text effect plugins
// are registered lazily with EffectManager::single when the first block needs
// them.
std::shared_ptr<markdown::BlockPlugin> create_markdown_effect_plugin();

}
