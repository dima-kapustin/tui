#include "EffectKit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace tui::effects::detail {

namespace {

constexpr auto PI = 3.14159265358979323846;
constexpr auto TAU = 6.28318530717958647692;

// ---------------------------------------------------------------------------
// beams

class BeamsEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  BeamsEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const ROW_SYMBOLS = std::array { Char { U'\x2582' }, Char { U'\x2581' }, Char { '_' } };
    static auto const COLUMN_SYMBOLS = std::array { Char { U'\x258C' }, Char { U'\x258D' }, Char { U'\x258E' }, Char { U'\x258F' } };
    static auto const BEAM_STOPS = std::vector<Color> { { 255, 255, 255 }, { 0, 209, 255 }, { 138, 0, 138 } };
    auto const &order = this->options.order;
    auto const vertical = order == Order::TOP_TO_BOTTOM or order == Order::BOTTOM_TO_TOP;
    auto const reverse = order == Order::RIGHT_TO_LEFT or order == Order::BOTTOM_TO_TOP
        or order == Order::DIAGONAL_TOP_RIGHT or order == Order::DIAGONAL_BOTTOM_RIGHT;
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const lanes = vertical ? columns : rows;
      auto const lane_reverse = vertical ? order == Order::RIGHT_TO_LEFT : order == Order::BOTTOM_TO_TOP;
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const lane = vertical ? column : row;
          auto const along_count = vertical ? rows : columns;
          auto const along_index = vertical ? row : column;
          auto const along = along_count > 1
              ? double(reverse ? along_count - 1 - along_index : along_index) / double(along_count - 1)
              : 0.0;
          double lane_rank = 0.0;
          if (lanes > 1) {
            if (order == Order::RANDOM) {
              lane_rank = noise(lane, vertical ? 1 : 0, 9, this->options.seed);
            } else if (order == Order::CENTER_OUT or order == Order::CENTER_IN) {
              auto const half = double(lanes - 1) / 2.0;
              auto const distance = std::abs(double(lane) - half) / half;
              lane_rank = order == Order::CENTER_IN ? 1.0 - distance : distance;
            } else {
              lane_rank = double(lane_reverse ? lanes - 1 - lane : lane) / double(lanes - 1);
            }
          }
          auto const p = segment(progress, lane_rank * 0.35, 1.0);
          auto const d = p * 1.25 - 0.05 - along;
          if (d <= 0.0) {
            continue;
          }
          if (d >= 0.18) {
            put_cell(grid, column, row, cell);
            continue;
          }
          auto const u = clamp01(d / 0.18);
          auto mark = cell;
          if (vertical) {
            auto const index = std::min(COLUMN_SYMBOLS.size() - 1, std::size_t(u * double(COLUMN_SYMBOLS.size())));
            mark.glyph = COLUMN_SYMBOLS[index];
          } else {
            auto const index = std::min(ROW_SYMBOLS.size() - 1, std::size_t(u * double(ROW_SYMBOLS.size())));
            mark.glyph = ROW_SYMBOLS[index];
          }
          mark.foreground = gradient_color(BEAM_STOPS, u);
          put_cell(grid, column, row, mark);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// binarypath

class BinaryPathEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  BinaryPathEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const BINARY_STOPS = std::vector<Color> { { 4, 78, 41 }, { 21, 126, 56 }, { 69, 191, 85 }, { 149, 237, 135 } };
    auto const frame = std::uint64_t(std::max(0.0, progress) * 90.0);
    auto const &order = this->options.order;
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto start_of = [&](int column, int row, double &start_x, double &start_y) {
        switch (order) {
        case Order::LEFT_TO_RIGHT:
          start_x = -3.0;
          start_y = row;
          return;
        case Order::RIGHT_TO_LEFT:
          start_x = columns + 2.0;
          start_y = row;
          return;
        case Order::TOP_TO_BOTTOM:
          start_x = column;
          start_y = -2.0;
          return;
        case Order::BOTTOM_TO_TOP:
          start_x = column;
          start_y = rows + 1.0;
          return;
        case Order::DIAGONAL_TOP_LEFT:
          start_x = -3.0;
          start_y = -2.0;
          return;
        case Order::DIAGONAL_TOP_RIGHT:
          start_x = columns + 2.0;
          start_y = -2.0;
          return;
        case Order::DIAGONAL_BOTTOM_LEFT:
          start_x = -3.0;
          start_y = rows + 1.0;
          return;
        case Order::DIAGONAL_BOTTOM_RIGHT:
          start_x = columns + 2.0;
          start_y = rows + 1.0;
          return;
        default:
          break;
        }
        auto const edge = noise(column, row, 11, this->options.seed);
        if (edge < 0.25) {
          start_x = -3.0;
          start_y = row;
        } else if (edge < 0.5) {
          start_x = columns + 2.0;
          start_y = row;
        } else if (edge < 0.75) {
          start_x = column;
          start_y = -2.0;
        } else {
          start_x = column;
          start_y = rows + 1.0;
        }
      };
      // Bits move first and settled cells land last, so a bit passing over a
      // home does not hide the text already revealed there.
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(order, column, row, columns, rows, this->options.seed);
          auto const t = segment(progress, rank * 0.3, rank * 0.3 + 0.6);
          if (t <= 0.0 or t >= 1.0) {
            continue;
          }
          auto start_x = 0.0;
          auto start_y = 0.0;
          start_of(column, row, start_x, start_y);
          auto const u = ease(Easing::QUAD_OUT, t);
          auto const x = lerp(start_x, double(column), u);
          auto const y = lerp(start_y, double(row), u);
          auto const bit = noise(column, row, frame, this->options.seed) < 0.5 ? Char { '0' } : Char { '1' };
          put_glyph(grid, rounded(x), rounded(y), bit, gradient_color(BINARY_STOPS, clamp01(t)));
        }
      }
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(order, column, row, columns, rows, this->options.seed);
          auto const t = segment(progress, rank * 0.3, rank * 0.3 + 0.6);
          if (t >= 1.0) {
            put_cell(grid, column, row, cell);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// burn

class BurnEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  BurnEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const START_COLOR = Color { 131, 115, 115 };
    static auto const FIRE_END = Color { 81, 1, 0 };
    static auto const FIRE_STOPS = std::vector<Color> { { 255, 255, 255 }, { 255, 247, 93 }, { 254, 101, 13 }, { 138, 0, 60 }, { 81, 1, 0 } };
    static auto const BURN_SYMBOLS = std::array { Char { '\'' }, Char { '.' }, Char { U'\x2596' }, Char { U'\x2599' }, Char { U'\x2588' }, Char { U'\x259C' }, Char { U'\x2580' }, Char { U'\x259D' }, Char { '.' } };
    static auto const SMOKE_SYMBOLS = std::array { Char { '.' }, Char { ',' }, Char { '\'' }, Char { '`' }, Char { '#' }, Char { '*' } };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const start = rank * 0.45;
          auto const u = segment(progress, start, start + 0.45);
          auto mark = cell;
          if (u <= 0.0) {
            mark.foreground = START_COLOR;
            put_cell(grid, column, row, mark);
            continue;
          }
          if (u < 0.75) {
            auto const t = u / 0.75;
            auto const index = std::min(BURN_SYMBOLS.size() - 1, std::size_t(t * double(BURN_SYMBOLS.size())));
            mark.glyph = BURN_SYMBOLS[index];
            mark.foreground = gradient_color(FIRE_STOPS, t);
            put_cell(grid, column, row, mark);
            continue;
          }
          if (u < 1.0) {
            auto const t = (u - 0.75) / 0.25;
            mark.foreground = cell.foreground ? mix_color(FIRE_END, *cell.foreground, t) : FIRE_END;
            put_cell(grid, column, row, mark);
            continue;
          }
          put_cell(grid, column, row, cell);
          auto const smoke = segment(progress, start + 0.45, start + 0.9);
          if (smoke > 0.0) {
            for (auto k = 0; k < 2; ++k) {
              if (noise(column, row, 20 + k, this->options.seed) > 0.5) {
                continue;
              }
              auto const x = double(column) + (noise(column, row, 30 + k, this->options.seed) - 0.5) * 2.0 - smoke * 1.5;
              auto const y = double(row) - smoke * (2.0 + double(k));
              auto const symbol = SMOKE_SYMBOLS[std::size_t(noise(column, row, 40 + k, this->options.seed) * double(SMOKE_SYMBOLS.size())) % SMOKE_SYMBOLS.size()];
              put_glyph(grid, rounded(x), rounded(y), symbol, mix_color(Color { 200, 200, 200 }, Color { 45, 45, 45 }, smoke));
            }
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// colorshift

class ColorshiftEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  ColorshiftEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const RAINBOW = std::vector<Color> {
      { 232, 20, 22 },
      { 255, 165, 0 },
      { 250, 235, 54 },
      { 121, 195, 20 },
      { 72, 125, 231 },
      { 75, 54, 157 },
      { 112, 54, 157 },
    };
    auto const p = clamp01(progress);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const settle = ease(Easing::QUAD_IN, segment(p, 0.8, 1.0));
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const position = std::fmod(rank * 0.75 + p * 2.0, 1.0);
          auto const color = gradient_color(RAINBOW, position);
          auto mark = cell;
          if (cell.foreground) {
            mark.foreground = mix_color(color, *cell.foreground, settle);
          } else {
            mark.foreground = color;
          }
          put_cell(grid, column, row, mark);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// highlight

class HighlightEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  HighlightEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const WHITE = Color { 255, 255, 255 };
    auto const p = clamp01(progress);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const front = p * 1.4 - 0.2;
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const distance = std::abs(rank - front);
          auto const intensity = distance < 0.16 ? 1.0 - distance / 0.16 : 0.0;
          auto mark = cell;
          if (cell.foreground and intensity > 0.0) {
            auto const mixed = mix_color(*cell.foreground, WHITE, 0.3 * intensity);
            mark.foreground = adjust_brightness(mixed, 1.0 + 0.75 * intensity);
          }
          put_cell(grid, column, row, mark);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// laseretch

class LaserEtchEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  LaserEtchEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const LASER_STOPS = std::vector<Color> { { 255, 255, 255 }, { 55, 108, 255 } };
    static auto const COOL_STOPS = std::vector<Color> { { 255, 230, 128 }, { 255, 123, 0 } };
    static auto const SPARK_STOPS = std::vector<Color> { { 255, 255, 255 }, { 255, 230, 128 }, { 255, 123, 0 }, { 26, 9, 0 } };
    static auto const SPARK_SYMBOLS = std::array { Char { '*' }, Char { '.' }, Char { '\'' } };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const start = rank * 0.45;
          auto const etched = segment(progress, start, start + 0.12);
          if (etched <= 0.0) {
            continue;
          }
          auto mark = cell;
          if (etched < 1.0) {
            mark.foreground = gradient_color(LASER_STOPS, etched);
            put_cell(grid, column, row, mark);
            continue;
          }
          auto const cool = segment(progress, start + 0.12, start + 0.12 + 0.3);
          if (cool < 1.0) {
            auto const hot = gradient_color(COOL_STOPS, cool);
            mark.foreground = cell.foreground ? mix_color(hot, *cell.foreground, cool) : hot;
            put_cell(grid, column, row, mark);
            if (cool > 0.05 and cool < 0.9 and noise(column, row, 5, this->options.seed) < 0.4) {
              auto const x = double(column) + (noise(column, row, 6, this->options.seed) - 0.5) * 3.0 * cool;
              auto const y = double(row) - cool * 2.5;
              auto const symbol = SPARK_SYMBOLS[std::size_t(noise(column, row, 7, this->options.seed) * double(SPARK_SYMBOLS.size())) % SPARK_SYMBOLS.size()];
              put_glyph(grid, rounded(x), rounded(y), symbol, gradient_color(SPARK_STOPS, cool));
            }
          } else {
            put_cell(grid, column, row, cell);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// matrix

class MatrixEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  MatrixEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const SYMBOLS = std::array { Char { '2' }, Char { '5' }, Char { '9' }, Char { '8' }, Char { 'Z' }, Char { '*' }, Char { ')' }, Char { ':' }, Char { '.' }, Char { '=' }, Char { '+' }, Char { '-' }, Char { '|' }, Char { '_' } };
    static auto const RAIN_STOPS = std::vector<Color> { { 219, 255, 219 }, { 146, 190, 146 }, { 24, 83, 24 } };
    static auto const HIGHLIGHT = Color { 219, 255, 219 };
    auto const p = clamp01(progress);
    auto const frame = std::uint64_t(p * 120.0);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      if (p < 0.85) {
        auto const trail = std::max(2, rows / 3);
        auto const span = double(rows + trail + 2);
        auto const fade = 1.0 - clamp01(p / 0.85) * 0.6;
        for (auto column = 0; column < columns; ++column) {
          auto const speed = (2.0 + noise(column, 0, 1, this->options.seed) * 1.5) * span;
          auto const offset = noise(column, 0, 2, this->options.seed) * span;
          auto const head = std::fmod(p * speed + offset, span);
          for (auto row = 0; row < rows; ++row) {
            auto const distance = head - double(row);
            if (distance < 0.0 or distance >= double(trail)) {
              continue;
            }
            auto const intensity = 1.0 - distance / double(trail);
            auto const glyph = SYMBOLS[std::size_t(noise(column, row, frame, this->options.seed) * double(SYMBOLS.size())) % SYMBOLS.size()];
            auto const color = distance < 0.75 ? HIGHLIGHT : gradient_color(RAIN_STOPS, 1.0 - intensity);
            put_glyph(grid, column, row, glyph, adjust_brightness(color, fade));
          }
        }
      }
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const start = 0.5 + 0.3 * rank;
          auto const u = segment(p, start, start + 0.2);
          if (u <= 0.0) {
            continue;
          }
          auto mark = cell;
          if (u < 0.5) {
            mark.glyph = SYMBOLS[std::size_t(noise(column, row, frame, this->options.seed ^ 0x9E3779B97F4A7C15ULL) * double(SYMBOLS.size())) % SYMBOLS.size()];
            mark.foreground = HIGHLIGHT;
          } else if (u < 1.0) {
            auto const t = (u - 0.5) / 0.5;
            if (cell.foreground) {
              mark.foreground = mix_color(HIGHLIGHT, *cell.foreground, t);
            }
          }
          put_cell(grid, column, row, mark);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// smoke

class SmokeEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  SmokeEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const START_COLOR = Color { 122, 122, 122 };
    static auto const SMOKE_SYMBOLS = std::array { Char { U'\x2591' }, Char { U'\x2592' }, Char { U'\x2593' }, Char { U'\x2592' }, Char { U'\x2591' } };
    auto const p = clamp01(progress);
    constexpr auto WIDTH = 0.25;
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const front = p * 1.4 - 0.1;
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const d = front - rank;
          auto mark = cell;
          if (d <= 0.0) {
            mark.foreground = START_COLOR;
            put_cell(grid, column, row, mark);
            continue;
          }
          if (d < WIDTH) {
            auto const u = clamp01(d / WIDTH);
            auto const index = std::min(SMOKE_SYMBOLS.size() - 1, std::size_t(u * double(SMOKE_SYMBOLS.size())));
            mark.glyph = SMOKE_SYMBOLS[index];
            auto const puff = mix_color(Color { 45, 45, 45 }, Color { 240, 240, 240 }, std::sin(u * PI));
            mark.foreground = cell.foreground ? mix_color(puff, *cell.foreground, u) : puff;
            put_cell(grid, column, row, mark);
            continue;
          }
          put_cell(grid, column, row, cell);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// spotlights

class SpotlightsEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  SpotlightsEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const WHITE = Color { 255, 255, 255 };
    auto const p = clamp01(progress);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const center_x = double(columns - 1) / 2.0;
      auto const center_y = double(rows - 1) / 2.0;
      auto const orbit_x = std::max(1.0, double(columns) * 0.35);
      auto const orbit_y = std::max(1.0, double(rows) * 0.35);
      auto const base_radius = std::max(2.0, double(std::max(columns, rows)) * 0.18);
      auto const search = segment(p, 0.0, 0.55);
      auto const converge = ease(Easing::QUAD_IN_OUT, segment(p, 0.55, 0.72));
      auto const expand = ease(Easing::QUAD_OUT, segment(p, 0.72, 0.95));
      auto const radius = lerp(base_radius, std::max(double(columns) * 1.3, double(rows) * 1.6), expand);
      auto spot = [&](int index) {
        auto const phase = noise(index, 0, 1, this->options.seed) * TAU;
        auto const sx = center_x + std::cos(search * TAU * (0.8 + 0.17 * index) + phase) * orbit_x;
        auto const sy = center_y + std::sin(search * TAU * (1.05 + 0.13 * index) + phase * 1.4) * orbit_y;
        return std::pair { lerp(sx, center_x, converge), lerp(sy, center_y, converge) };
      };
      auto const spots = std::array { spot(0), spot(1), spot(2) };
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto intensity = 0.0;
          for (auto const &[spot_x, spot_y] : spots) {
            auto const dx = double(column) - spot_x;
            auto const dy = (double(row) - spot_y) * 2.0;
            auto const distance = std::sqrt(dx * dx + dy * dy);
            intensity = std::max(intensity, clamp01((1.0 - distance / radius) / 0.7));
          }
          auto mark = cell;
          if (cell.foreground) {
            auto const dim = adjust_brightness(*cell.foreground, 0.22);
            auto const lit = mix_color(*cell.foreground, WHITE, 0.15 * intensity);
            mark.foreground = mix_color(dim, lit, intensity);
          }
          put_cell(grid, column, row, mark);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// synthgrid

class SynthGridEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  SynthGridEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const GRID_STOPS = std::vector<Color> { { 204, 0, 204 }, { 255, 255, 255 } };
    static auto const TEXT_STOPS = std::vector<Color> { { 138, 0, 138 }, { 0, 209, 255 }, { 255, 255, 255 } };
    static auto const GENERATION = std::array { Char { U'\x2591' }, Char { U'\x2592' }, Char { U'\x2593' } };
    auto const p = clamp01(progress);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const grid_front = segment(p, 0.02, 0.35) * 1.25;
      auto const grid_fade = segment(p, 0.55, 0.8);
      if (grid_front > 0.0 and grid_fade < 1.0) {
        for (auto row = 0; row < rows; ++row) {
          for (auto column = 0; column < columns; ++column) {
            auto const horizontal_line = row % 2 == 0;
            auto const vertical_line = column % 4 == 0;
            if (not horizontal_line and not vertical_line) {
              continue;
            }
            auto const rank = order_rank(Order::CENTER_OUT, column, row, columns, rows, 0);
            if (rank > grid_front) {
              continue;
            }
            auto const gradient_t = (columns > 1 ? double(column) / double(columns - 1) : 0.0) * 0.5
                + (rows > 1 ? double(row) / double(rows - 1) : 0.0) * 0.5;
            auto const color = adjust_brightness(gradient_color(GRID_STOPS, gradient_t), 1.0 - 0.7 * grid_fade);
            put_glyph(grid, column, row, vertical_line ? Char { U'\x2502' } : Char { U'\x2500' }, color);
          }
        }
      }
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const start = 0.25 + 0.35 * rank;
          auto const u = segment(p, start, start + 0.35);
          if (u <= 0.0) {
            continue;
          }
          auto mark = cell;
          auto const gradient_t = (columns > 1 ? double(column) / double(columns - 1) : 0.0) * 0.5
              + (rows > 1 ? double(row) / double(rows - 1) : 0.0) * 0.5;
          auto const color = gradient_color(TEXT_STOPS, gradient_t);
          if (u < 0.5) {
            auto const index = std::min(GENERATION.size() - 1, std::size_t(u * 2.0 * double(GENERATION.size())));
            mark.glyph = GENERATION[index];
            mark.foreground = color;
          } else if (u < 1.0 and cell.foreground) {
            mark.foreground = mix_color(color, *cell.foreground, ease(Easing::QUAD_OUT, (u - 0.5) / 0.5));
          }
          put_cell(grid, column, row, mark);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// thunderstorm

class ThunderstormEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  ThunderstormEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const STORM_COLOR = Color { 104, 163, 232 };
    static auto const GLOW_COLOR = Color { 239, 84, 17 };
    static auto const WHITE = Color { 255, 255, 255 };
    static auto const RAIN_STOPS = std::vector<Color> { { 104, 163, 232 }, { 60, 100, 160 }, { 35, 55, 95 } };
    static auto const RAIN_SYMBOLS = std::array { Char { '\\' }, Char { '.' }, Char { ',' } };
    auto const p = clamp01(progress);
    auto const frame = std::uint64_t(p * 90.0);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const storm = 1.0 - segment(p, 0.65, 0.85);
      auto flash = 0.0;
      auto flash_index = 0;
      for (auto k = 0; k < 4; ++k) {
        auto const distance = std::abs(p - (0.12 + 0.16 * k));
        if (distance < 0.03) {
          auto const intensity = 1.0 - distance / 0.03;
          if (intensity > flash) {
            flash = intensity;
            flash_index = k;
          }
        }
      }
      if (storm > 0.0) {
        auto const span = double(rows + 4);
        for (auto column = 0; column < columns; ++column) {
          if (noise(column, 0, 31, this->options.seed) >= storm) {
            continue;
          }
          auto const speed = (2.2 + noise(column, 0, 32, this->options.seed) * 1.4) * span;
          auto const offset = noise(column, 0, 33, this->options.seed) * span;
          auto const head = std::fmod(p * speed + offset, span);
          for (auto row = 0; row < rows; ++row) {
            auto const distance = head - double(row);
            if (distance < 0.0 or distance >= 2.0) {
              continue;
            }
            auto const intensity = 1.0 - distance / 2.0;
            auto const symbol = RAIN_SYMBOLS[std::size_t(noise(column, row, frame, this->options.seed) * double(RAIN_SYMBOLS.size())) % RAIN_SYMBOLS.size()];
            put_glyph(grid, column, row, symbol, adjust_brightness(gradient_color(RAIN_STOPS, 1.0 - intensity), storm));
          }
        }
      }
      auto const tint = ease(Easing::QUAD_IN, segment(p, 0.65, 0.95));
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto mark = cell;
          auto const base = cell.foreground ? mix_color(*cell.foreground, STORM_COLOR, 0.55) : STORM_COLOR;
          auto const glowing = mix_color(base, GLOW_COLOR, 0.35 * flash);
          auto const bright = mix_color(glowing, WHITE, 0.85 * flash);
          mark.foreground = cell.foreground ? mix_color(bright, *cell.foreground, tint) : bright;
          put_cell(grid, column, row, mark);
        }
      }
      if (flash > 0.15) {
        auto const bolt_x = int(noise(flash_index, 0, 41, this->options.seed) * double(std::max(1, columns)));
        auto const bottom = std::max(1, int(double(rows) * 0.7));
        for (auto row = 0; row < bottom; ++row) {
          auto const x = bolt_x + int(std::sin(double(row) * 0.9 + double(flash_index)) * 1.5);
          put_glyph(grid, x, row, Char { U'\x2502' }, mix_color(STORM_COLOR, WHITE, flash));
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// vhstape

class VhsTapeEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  VhsTapeEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const GLITCH_COLORS = std::array { Color { 255, 255, 255 }, Color { 255, 0, 0 }, Color { 0, 255, 0 }, Color { 0, 0, 255 }, Color { 255, 255, 255 } };
    static auto const NOISE_COLORS = std::array { Color { 30, 30, 31 }, Color { 60, 59, 61 }, Color { 109, 108, 112 }, Color { 162, 161, 166 }, Color { 203, 201, 207 }, Color { 255, 255, 255 } };
    static auto const NOISE_SYMBOLS = std::array { Char { U'\x2591' }, Char { U'\x2592' }, Char { U'\x2593' }, Char { U'\x2588' }, Char { '?' }, Char { '#' }, Char { ':' } };
    auto const p = clamp01(progress);
    auto const frame = std::uint64_t(p * 120.0);
    auto const env = std::sin(p * PI);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        auto const phase = noise(0, row, 1, this->options.seed) * TAU;
        auto const wave = std::sin(p * TAU * 2.5 + phase);
        auto const active = wave > 0.4 ? (wave - 0.4) / 0.6 : 0.0;
        auto const jitter = std::sin(p * TAU * 7.0 + phase * 1.7) * 4.0 * active * env;
        auto const shift = rounded(jitter);
        auto const glitch = clamp01(active * env * 1.4);
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto mark = cell;
          auto const display_column = columns > 0 ? ((column + shift) % columns + columns) % columns : column;
          if (glitch > 0.0) {
            auto const color_index = std::size_t(noise(column, row, frame, this->options.seed) * double(GLITCH_COLORS.size())) % GLITCH_COLORS.size();
            mark.foreground = cell.foreground ? mix_color(*cell.foreground, GLITCH_COLORS[color_index], 0.8 * glitch) : GLITCH_COLORS[color_index];
            if (noise(column, row, frame ^ 0xA5A5A5A5ULL, this->options.seed) < 0.2 * glitch) {
              mark.glyph = NOISE_SYMBOLS[std::size_t(noise(column, row, frame ^ 0x5A5A5A5AULL, this->options.seed) * double(NOISE_SYMBOLS.size())) % NOISE_SYMBOLS.size()];
            }
          }
          put_cell(grid, display_column, row, mark);
        }
      }
      if (env > 0.0) {
        for (auto row = 0; row < rows; ++row) {
          for (auto column = 0; column < columns; ++column) {
            if (noise(column, row, frame, this->options.seed ^ 0x1234567890ABCDEFULL) >= 0.02 * env) {
              continue;
            }
            auto const symbol_index = std::size_t(noise(column, row, frame, this->options.seed ^ 0x0F0F0F0F0F0F0F0FULL) * double(NOISE_SYMBOLS.size())) % NOISE_SYMBOLS.size();
            auto const color_index = std::size_t(noise(column, row, frame, this->options.seed ^ 0xF0F0F0F0F0F0F0F0ULL) * double(NOISE_COLORS.size())) % NOISE_COLORS.size();
            put_glyph(grid, column, row, NOISE_SYMBOLS[symbol_index], NOISE_COLORS[color_index]);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// waves

class WavesEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  WavesEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const WAVE_SYMBOLS = std::array<Char, 15> {
      Char { U'\x2581' }, Char { U'\x2582' }, Char { U'\x2583' }, Char { U'\x2584' }, Char { U'\x2585' }, Char { U'\x2586' }, Char { U'\x2587' },
      Char { U'\x2588' },
      Char { U'\x2587' }, Char { U'\x2586' }, Char { U'\x2585' }, Char { U'\x2584' }, Char { U'\x2583' }, Char { U'\x2582' }, Char { U'\x2581' },
    };
    static auto const WAVE_STOPS = std::vector<Color> { { 240, 255, 101 }, { 255, 177, 2 }, { 49, 160, 212 }, { 255, 177, 2 }, { 240, 255, 101 } };
    auto const p = clamp01(progress);
    constexpr auto WAVES = 5;
    constexpr auto SPACING = 0.22;
    constexpr auto WIDTH = 0.14;
    auto const lead = p * 2.6 - 0.5;
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      if (progress >= 1.0) {
        grid = target.final_grid;
        continue;
      }
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto best = 0.0;
          auto phase = 0.0;
          for (auto wave = 0; wave < WAVES; ++wave) {
            auto const position = lead - double(wave) * SPACING;
            auto const offset = (rank - position) / WIDTH;
            if (std::abs(offset) < 1.0) {
              auto const intensity = 1.0 - std::abs(offset);
              if (intensity > best) {
                best = intensity;
                phase = offset;
              }
            }
          }
          if (best > 0.0) {
            auto mark = cell;
            auto const symbol_index = std::min(WAVE_SYMBOLS.size() - 1, std::size_t((phase + 1.0) * 0.5 * double(WAVE_SYMBOLS.size())));
            mark.glyph = WAVE_SYMBOLS[symbol_index];
            mark.foreground = gradient_color(WAVE_STOPS, 1.0 - best);
            put_cell(grid, column, row, mark);
            continue;
          }
          if (rank <= lead + WIDTH) {
            put_cell(grid, column, row, cell);
          }
        }
      }
    }
  }
};

}

std::unique_ptr<Effect> make_beams(EffectRequest const &request) {
  auto effect = std::make_unique<BeamsEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_binarypath(EffectRequest const &request) {
  auto effect = std::make_unique<BinaryPathEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_burn(EffectRequest const &request) {
  auto effect = std::make_unique<BurnEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_colorshift(EffectRequest const &request) {
  auto effect = std::make_unique<ColorshiftEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_highlight(EffectRequest const &request) {
  auto effect = std::make_unique<HighlightEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_laseretch(EffectRequest const &request) {
  auto effect = std::make_unique<LaserEtchEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_matrix(EffectRequest const &request) {
  auto effect = std::make_unique<MatrixEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_smoke(EffectRequest const &request) {
  auto effect = std::make_unique<SmokeEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_spotlights(EffectRequest const &request) {
  auto effect = std::make_unique<SpotlightsEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_synthgrid(EffectRequest const &request) {
  auto effect = std::make_unique<SynthGridEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_thunderstorm(EffectRequest const &request) {
  auto effect = std::make_unique<ThunderstormEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_vhstape(EffectRequest const &request) {
  auto effect = std::make_unique<VhsTapeEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_waves(EffectRequest const &request) {
  auto effect = std::make_unique<WavesEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

}
