#pragma once

namespace tui {

// Default size of one terminal cell in the sixel renderer, in pixels. The real
// size is queried from the terminal at startup (see SixelScreen::get_cell_width);
// these are only the fallback defaults.
constexpr int SIXEL_CELL_WIDTH = 16;
constexpr int SIXEL_CELL_HEIGHT = 32;

}
