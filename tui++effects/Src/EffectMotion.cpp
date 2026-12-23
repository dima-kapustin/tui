#include "EffectKit.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace tui::effects::detail {

namespace {

// ---------------------------------------------------------------------------
// expand

class ExpandEffect final: public TextGridEffect {
public:
  ExpandEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    auto const t = ease(Easing::QUART_OUT, clamp01(progress));
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const center_x = double(columns - 1) / 2.0;
      auto const center_y = double(rows - 1) / 2.0;
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          put_cell(grid, rounded(lerp(center_x, column, t)), rounded(lerp(center_y, row, t)), cell);
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// middleout

class MiddleOutEffect final: public TextGridEffect {
public:
  MiddleOutEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    auto const ramp = GlyphRamp::shades();
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const center_x = double(columns - 1) / 2.0;
      auto const center_y = double(rows - 1) / 2.0;
      auto const half_x = std::max(1.0, center_x);
      auto const half_y = std::max(1.0, double(rows - 1) / 2.0);
      auto const center_row = int(center_y);
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const hr = clamp01(std::abs(double(column) - center_x) / half_x);
          auto const vr = clamp01(std::abs(double(row) - center_y) / half_y);
          if (progress < 0.5) {
            if (row != center_row) {
              continue;
            }
            auto const t = progress / 0.5;
            auto const u = clamp01((t - hr * 0.7) / 0.3);
            if (u <= 0.0) {
              continue;
            }
            auto mark = cell;
            if (u < 1.0) {
              mark.glyph = ramp.at(u);
            }
            put_cell(grid, column, row, mark);
            continue;
          }
          if (row == center_row) {
            put_cell(grid, column, row, cell);
            continue;
          }
          auto const t = (progress - 0.5) / 0.5;
          auto const rank = vr * 0.85 + hr * 0.15;
          auto const u = clamp01((t - rank * 0.7) / 0.3);
          if (u <= 0.0) {
            continue;
          }
          auto mark = cell;
          if (u < 1.0) {
            mark.glyph = ramp.at(u);
          }
          put_cell(grid, column, row, mark);
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// slide

class SlideEffect final: public TextGridEffect {
public:
  SlideEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    auto const &order = this->options.order;
    auto const horizontal = order != Order::TOP_TO_BOTTOM and order != Order::BOTTOM_TO_TOP;
    auto const from_end = order == Order::RIGHT_TO_LEFT or order == Order::DIAGONAL_TOP_RIGHT
        or order == Order::BOTTOM_TO_TOP;
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          double group_rank = 0;
          if (order == Order::RANDOM) {
            group_rank = noise(row, column, 1, this->options.seed) * 0.6;
          } else if (order == Order::CENTER_OUT or order == Order::CENTER_IN) {
            group_rank = order_rank(order, column, row, columns, rows, this->options.seed) * 0.6;
          } else if (horizontal) {
            group_rank = rows > 1 ? double(from_end ? rows - 1 - row : row) / double(rows - 1) : 0.0;
          } else {
            group_rank = columns > 1 ? double(column) / double(columns - 1) : 0.0;
          }
          auto const u = ease(Easing::QUAD_OUT, segment(progress, group_rank * 0.5, group_rank * 0.5 + 0.5));
          auto start_x = double(column);
          auto start_y = double(row);
          if (horizontal) {
            start_x = from_end ? double(column + columns + 2) : double(column - columns - 2);
          } else {
            start_y = from_end ? double(row + rows + 2) : double(row - rows - 2);
          }
          put_cell(grid, rounded(lerp(start_x, column, u)), rounded(lerp(start_y, row, u)), cell);
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// slice

class SliceEffect final: public TextGridEffect {
public:
  SliceEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    auto const t = ease(Easing::EXPO_IN_OUT, clamp01(progress));
    auto const vertical_split = this->options.order != Order::TOP_TO_BOTTOM and this->options.order != Order::BOTTOM_TO_TOP;
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto start_x = double(column);
          auto start_y = double(row);
          auto const offset = double(std::max(2, (vertical_split ? columns : rows) / 4));
          if (vertical_split) {
            auto const right_half = column >= columns / 2;
            start_x = right_half ? double(column) + offset : double(column) - offset;
          } else {
            auto const bottom_half = row >= rows / 2;
            start_y = bottom_half ? double(row) + offset : double(row) - offset;
          }
          put_cell(grid, rounded(lerp(start_x, column, t)), rounded(lerp(start_y, row, t)), cell);
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// pour

class PourEffect final: public TextGridEffect {
public:
  PourEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    auto const &order = this->options.order;
    auto const horizontal = order == Order::LEFT_TO_RIGHT or order == Order::RIGHT_TO_LEFT;
    auto const from_end = order == Order::RIGHT_TO_LEFT or order == Order::BOTTOM_TO_TOP;
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const perpendicular = horizontal
              ? (rows > 1 ? double(row) / double(rows - 1) : 0.0)
              : (columns > 1 ? double(column) / double(columns - 1) : 0.0);
          auto const delay = perpendicular * 0.25;
          auto const u = ease(Easing::QUAD_IN, segment(progress, delay, delay + 0.75));
          auto start_x = double(column);
          auto start_y = double(row);
          if (horizontal) {
            start_x = from_end ? double(columns) : -1.0;
          } else {
            start_y = from_end ? double(rows) : -1.0;
          }
          put_cell(grid, rounded(lerp(start_x, column, u)), rounded(lerp(start_y, row, u)), cell);
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// scattered

class ScatteredEffect final: public TextGridEffect {
public:
  ScatteredEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const max_x = std::max(1, columns - 1);
      auto const max_y = std::max(1, rows - 1);
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const from_x = double(rounded(noise(column, row, 1, this->options.seed) * max_x));
          auto const from_y = double(rounded(noise(column, row, 2, this->options.seed) * max_y));
          auto const delay = noise(column, row, 3, this->options.seed) * 0.15;
          auto const t = ease(Easing::BACK_IN_OUT, segment(progress, delay, delay + 0.8));
          put_cell(grid, rounded(lerp(from_x, column, t)), rounded(lerp(from_y, row, t)), cell);
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// unstable

class UnstableEffect final: public TextGridEffect {
public:
  UnstableEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    constexpr auto UNSTABLE = Color { 255, 70, 190 };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const center_x = double(columns - 1) / 2.0;
      auto const center_y = double(rows - 1) / 2.0;
      auto const half_x = std::max(1.0, center_x);
      auto const half_y = std::max(1.0, double(rows - 1) / 2.0);
      auto const max_x = std::max(1, columns - 1);
      auto const max_y = std::max(1, rows - 1);
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const jitter_x = noise(column, row, 1, this->options.seed) * max_x;
          auto const jitter_y = noise(column, row, 2, this->options.seed) * max_y;
          auto const dx = jitter_x - center_x;
          auto const dy = jitter_y - center_y;
          auto const edge = std::max(std::abs(dx) / half_x, std::abs(dy) / half_y);
          auto const rim_x = edge > 1e-6 ? center_x + dx / edge : jitter_x;
          auto const rim_y = edge > 1e-6 ? center_y + dy / edge : jitter_y;
          auto mark = cell;
          if (progress < 0.3) {
            auto const shake = (1.0 - progress / 0.3) * 1.5;
            auto const phase = progress * 44.0 + noise(column, row, 3, this->options.seed) * 6.28;
            auto const x = jitter_x + std::sin(phase) * shake;
            auto const y = jitter_y + std::cos(phase) * shake * 0.5;
            mark.foreground = UNSTABLE;
            put_cell(grid, rounded(x), rounded(y), mark);
          } else if (progress < 0.55) {
            auto const t = ease(Easing::CUBIC_OUT, segment(progress, 0.3, 0.55));
            mark.foreground = UNSTABLE;
            put_cell(grid, rounded(lerp(jitter_x, rim_x, t)), rounded(lerp(jitter_y, rim_y, t)), mark);
          } else {
            auto const t = ease(Easing::BACK_OUT, segment(progress, 0.55, 1.0));
            if (cell.foreground) {
              mark.foreground = mix_color(UNSTABLE, *cell.foreground, clamp01(t));
            }
            put_cell(grid, rounded(lerp(rim_x, column, t)), rounded(lerp(rim_y, row, t)), mark);
          }
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// overflow

class OverflowEffect final: public TextGridEffect {
public:
  OverflowEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    constexpr auto OVERFLOW = Color { 255, 205, 80 };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      if (rows <= 0) {
        continue;
      }
      auto const period = double(rows + 1);
      for (auto row = 0; row < rows; ++row) {
        auto row_rank = double(row) / double(std::max(1, rows - 1));
        if (this->options.order == Order::BOTTOM_TO_TOP) {
          row_rank = 1.0 - row_rank;
        } else if (this->options.order == Order::RANDOM) {
          row_rank = noise(0, row, 1, this->options.seed);
        }
        auto const settle = 0.55 + 0.4 * row_rank;
        if (progress >= settle) {
          for (auto column = 0; column < columns; ++column) {
            put_cell(grid, column, row, target.final_grid.at(column, row));
          }
          continue;
        }
        auto const t = settle > 0.0 ? progress / settle : 1.0;
        auto const offset = -(1.0 - t) * 2.5 * period;
        auto const display_row = rounded(std::fmod(double(row) + offset + period * 4.0, period));
        if (display_row < 0 or display_row >= rows) {
          continue;
        }
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto mark = cell;
          if (cell.foreground) {
            mark.foreground = mix_color(OVERFLOW, *cell.foreground, t);
          }
          put_cell(grid, column, display_row, mark);
        }
      }
    }
  }

private:
  CellEffectOptions options;
};

// ---------------------------------------------------------------------------
// errorcorrect

class ErrorCorrectEffect final: public TextGridEffect {
  struct Moved {
    int home_column = 0;
    int home_row = 0;
    double start_x = 0;
    double start_y = 0;
    double delay = 0;
    double span = 1;
    bool paired = false;
    EffectCell cell;
  };

  CellEffectOptions options;
  std::vector<std::vector<Moved>> moves;

public:
  ErrorCorrectEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
    for (auto const &target : this->targets) {
      auto cells = collect_cells(target.final_grid);
      auto moved = std::vector<Moved> { };
      moved.reserve(cells.size());
      for (auto const &grid_cell : cells) {
        moved.push_back(Moved { grid_cell.column, grid_cell.row, double(grid_cell.column), double(grid_cell.row), 0.0, 1.0, false, grid_cell.cell });
      }
      auto const pair_count = cells.size() < 2 ? 0 : std::max<std::size_t>(1, cells.size() / 10);
      auto const order = shuffled_indices(cells.size(), this->options.seed);
      for (auto pair = std::size_t { 0 }; pair < pair_count; ++pair) {
        auto const left = order[pair * 2];
        auto const right = order[pair * 2 + 1];
        auto const delay = 0.2 + (pair_count > 1 ? 0.55 * double(pair) / double(pair_count - 1) : 0.0);
        auto &a = moved[left];
        auto &b = moved[right];
        a.start_x = double(b.home_column);
        a.start_y = double(b.home_row);
        a.delay = delay;
        a.span = 0.25;
        a.paired = true;
        b.start_x = double(a.home_column);
        b.start_y = double(a.home_row);
        b.delay = delay;
        b.span = 0.25;
        b.paired = true;
      }
      this->moves.push_back(std::move(moved));
    }
  }

  void apply(double progress) override {
    constexpr auto ERROR = Color { 231, 76, 60 };
    constexpr auto CORRECT = Color { 69, 191, 85 };
    for (auto index = std::size_t { 0 }; index < this->targets.size(); ++index) {
      auto &grid = this->targets[index].view->get_grid();
      grid.clear();
      for (auto const &cell : this->moves[index]) {
        if (not cell.paired) {
          put_cell(grid, cell.home_column, cell.home_row, cell.cell);
          continue;
        }
        auto const raw = segment(progress, cell.delay, cell.delay + cell.span);
        auto const t = ease(Easing::CUBIC_IN_OUT, raw);
        auto mark = cell.cell;
        if (raw <= 0.0) {
          mark.foreground = ERROR;
        } else if (raw < 1.0) {
          mark.foreground = cell.cell.foreground ? mix_color(CORRECT, *cell.cell.foreground, raw) : CORRECT;
        }
        put_cell(grid, rounded(lerp(cell.start_x, cell.home_column, t)), rounded(lerp(cell.start_y, cell.home_row, t)), mark);
      }
    }
  }
};

// ---------------------------------------------------------------------------
// print

class PrintEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  PrintEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    constexpr auto HEAD = Color { 255, 235, 160 };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      if (rows <= 0 or columns <= 0) {
        continue;
      }
      auto row_rank = [&](int row) {
        if (this->options.order == Order::BOTTOM_TO_TOP) {
          return rows > 1 ? double(rows - 1 - row) / double(rows - 1) : 0.0;
        }
        if (this->options.order == Order::RANDOM) {
          return noise(0, row, 1, this->options.seed);
        }
        return rows > 1 ? double(row) / double(rows - 1) : 0.0;
      };
      auto const row_span = std::max(0.2, 1.4 / double(rows));
      for (auto row = 0; row < rows; ++row) {
        auto const start = row_rank(row) * (1.0 - row_span);
        auto const local = segment(progress, start, start + row_span);
        if (local <= 0.0) {
          continue;
        }
        auto const typed_columns = local >= 1.0 ? columns : int(std::ceil(local * double(columns)));
        for (auto column = 0; column < std::min(typed_columns, columns); ++column) {
          put_cell(grid, column, row, target.final_grid.at(column, row));
        }
      }
      if (progress < 1.0) {
        auto rows_by_rank = std::vector<int>(rows);
        std::iota(rows_by_rank.begin(), rows_by_rank.end(), 0);
        std::sort(rows_by_rank.begin(), rows_by_rank.end(), [&](int left, int right) {
          auto const left_rank = row_rank(left);
          auto const right_rank = row_rank(right);
          return left_rank == right_rank ? left < right : left_rank < right_rank;
        });
        auto const line = clamp01(progress) * double(rows);
        auto const active_index = std::min(rows - 1, int(line));
        auto const active_column = std::min(columns - 1, int((line - double(active_index)) * double(columns)));
        put_glyph(grid, active_column, rows_by_rank[std::size_t(active_index)], Char { U'\x2588' }, HEAD);
      }
    }
  }
};

// ---------------------------------------------------------------------------
// randomsequence

class RandomSequenceEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  RandomSequenceEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const rank = noise(column, row, 1, this->options.seed);
          if (rank <= progress) {
            put_cell(grid, column, row, cell);
          }
        }
      }
    }
  }
};

}

std::unique_ptr<Effect> make_expand(EffectRequest const &request) {
  auto effect = std::make_unique<ExpandEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_middleout(EffectRequest const &request) {
  auto effect = std::make_unique<MiddleOutEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_slide(EffectRequest const &request) {
  auto effect = std::make_unique<SlideEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_slice(EffectRequest const &request) {
  auto effect = std::make_unique<SliceEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_pour(EffectRequest const &request) {
  auto effect = std::make_unique<PourEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_scattered(EffectRequest const &request) {
  auto effect = std::make_unique<ScatteredEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_unstable(EffectRequest const &request) {
  auto effect = std::make_unique<UnstableEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_overflow(EffectRequest const &request) {
  auto effect = std::make_unique<OverflowEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_errorcorrect(EffectRequest const &request) {
  auto effect = std::make_unique<ErrorCorrectEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_print(EffectRequest const &request) {
  auto effect = std::make_unique<PrintEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_randomsequence(EffectRequest const &request) {
  auto effect = std::make_unique<RandomSequenceEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

}
