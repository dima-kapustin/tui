#include "EffectKit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace tui::effects::detail {

namespace {

constexpr auto TAU = 6.28318530717958647692;

// ---------------------------------------------------------------------------
// bouncyballs

class BouncyBallsEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  BouncyBallsEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const BALL_COLORS = std::vector<Color> { { 209, 244, 165 }, { 150, 226, 164 }, { 90, 205, 169 }, { 199, 249, 204 } };
    static auto const BALL_SYMBOLS = std::vector<Char> { Char { '*' }, Char { 'o' }, Char { 'O' }, Char { '0' }, Char { '.' } };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        auto const row_rank = rows > 1 ? double(row) / double(rows - 1) : 0.0;
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const delay = row_rank * 0.2;
          auto const t = segment(progress, delay, delay + 0.65);
          if (t >= 1.0) {
            put_cell(grid, column, row, cell);
            continue;
          }
          auto const start_y = -2.0 - noise(column, row, 1, this->options.seed) * 3.0;
          auto const y = lerp(start_y, row, ease(Easing::BOUNCE_OUT, t));
          auto const symbol = BALL_SYMBOLS[std::min(BALL_SYMBOLS.size() - 1, std::size_t(noise(column, row, 2, this->options.seed) * double(BALL_SYMBOLS.size())))];
          auto const color = BALL_COLORS[std::min(BALL_COLORS.size() - 1, std::size_t(noise(column, row, 3, this->options.seed) * double(BALL_COLORS.size())))];
          put_glyph(grid, column, rounded(y), symbol, color);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// bubbles

class BubblesEffect final: public TextGridEffect {
  struct Bubble {
    std::vector<GridCell> members;
    double center_x = 0;
    double center_y = 0;
    double radius = 1;
    double phase = 0;
    double pop_start = 0.6;
    Color color { 140, 200, 255 };
  };

  CellEffectOptions options;
  std::vector<std::vector<Bubble>> groups;

public:
  BubblesEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
    static auto const PALETTE = std::vector<Color> { { 120, 200, 255 }, { 160, 140, 255 }, { 100, 240, 220 }, { 255, 160, 220 } };
    for (auto const &target : this->targets) {
      auto const columns = target.final_grid.get_columns();
      auto const block_columns = std::max(1, (columns + 5) / 6);
      auto buckets = std::map<int, std::vector<GridCell>> { };
      for (auto const &cell : collect_cells(target.final_grid)) {
        auto const id = (cell.row / 2) * block_columns + cell.column / 6;
        buckets[id].push_back(cell);
      }
      auto bubbles = std::vector<Bubble> { };
      for (auto &[id, members] : buckets) {
        auto bubble = Bubble { };
        bubble.members = std::move(members);
        for (auto const &member : bubble.members) {
          bubble.center_x += double(member.column);
          bubble.center_y += double(member.row);
        }
        bubble.center_x /= double(bubble.members.size());
        bubble.center_y /= double(bubble.members.size());
        bubble.radius = std::max(1.0, 0.8 * std::sqrt(double(bubble.members.size())));
        bubble.phase = noise(id, 0, 1, this->options.seed) * TAU;
        bubble.pop_start = 0.55 + 0.12 * noise(id, 0, 3, this->options.seed);
        bubble.color = PALETTE[std::min(PALETTE.size() - 1, std::size_t(noise(id, 0, 2, this->options.seed) * double(PALETTE.size())))];
        bubbles.push_back(std::move(bubble));
      }
      this->groups.push_back(std::move(bubbles));
    }
  }

  void apply(double progress) override {
    for (auto index = std::size_t { 0 }; index < this->targets.size(); ++index) {
      auto &grid = this->targets[index].view->get_grid();
      grid.clear();
      auto anchor = [](Bubble const &bubble, double at) {
        auto const t = clamp01(at / bubble.pop_start);
        auto const x = bubble.center_x + std::sin(t * TAU + bubble.phase) * 1.2;
        auto const y = lerp(-bubble.radius - 1.0, bubble.center_y, ease(Easing::SINE_OUT, t));
        return std::pair { x, y };
      };
      for (auto const &bubble : this->groups[index]) {
        auto const count = double(bubble.members.size());
        if (progress < bubble.pop_start) {
          auto const [ax, ay] = anchor(bubble, progress);
          for (auto member = std::size_t { 0 }; member < bubble.members.size(); ++member) {
            auto const angle = TAU * double(member) / count + progress * 8.0 + bubble.phase;
            auto mark = bubble.members[member].cell;
            mark.foreground = bubble.color;
            put_cell(grid, rounded(ax + std::cos(angle) * bubble.radius), rounded(ay + std::sin(angle) * bubble.radius * 0.5), mark);
          }
        } else {
          auto const [ax, ay] = anchor(bubble, bubble.pop_start);
          auto const pop = ease(Easing::CUBIC_OUT, segment(progress, bubble.pop_start, 1.0));
          for (auto member = std::size_t { 0 }; member < bubble.members.size(); ++member) {
            auto const angle = TAU * double(member) / count + bubble.pop_start * 8.0 + bubble.phase;
            auto const from_x = ax + std::cos(angle) * (bubble.radius + 1.0);
            auto const from_y = ay + std::sin(angle) * (bubble.radius + 1.0) * 0.5;
            auto const &home = bubble.members[member];
            auto mark = home.cell;
            if (mark.foreground) {
              mark.foreground = mix_color(bubble.color, *mark.foreground, pop);
            }
            put_cell(grid, rounded(lerp(from_x, home.column, pop)), rounded(lerp(from_y, home.row, pop)), mark);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// fireworks

class FireworksEffect final: public TextGridEffect {
  struct Shell {
    std::vector<GridCell> members;
    double origin_x = 0;
    double origin_y = 0;
    double start = 0;
    double radius = 2;
    Color color { 255, 200, 90 };
  };

  CellEffectOptions options;
  std::vector<std::vector<Shell>> shells;

public:
  FireworksEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
    static auto const PALETTE = std::vector<Color> { { 255, 120, 60 }, { 255, 220, 100 }, { 120, 220, 255 }, { 255, 120, 220 }, { 180, 255, 140 } };
    for (auto const &target : this->targets) {
      auto cells = collect_cells(target.final_grid);
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const shell_size = std::max<std::size_t>(2, std::max<std::size_t>(1, cells.size()) / 7);
      auto target_shells = std::vector<Shell> { };
      auto shell_index = 0;
      for (auto start = std::size_t { 0 }; start < cells.size(); start += shell_size) {
        auto shell = Shell { };
        auto const end = std::min(cells.size(), start + shell_size);
        shell.members.assign(cells.begin() + std::ptrdiff_t(start), cells.begin() + std::ptrdiff_t(end));
        shell.origin_x = noise(shell_index, 0, 1, this->options.seed) * std::max(1, columns - 1);
        shell.origin_y = noise(shell_index, 0, 2, this->options.seed) * std::max(1.0, double(rows) * 0.35);
        shell.start = (shell_index % 4) * 0.08;
        shell.radius = std::max(1.0, double(columns) * 0.1);
        shell.color = PALETTE[std::size_t(shell_index) % PALETTE.size()];
        target_shells.push_back(std::move(shell));
        ++shell_index;
      }
      this->shells.push_back(std::move(target_shells));
    }
  }

  void apply(double progress) override {
    constexpr auto BRIGHT = Color { 255, 255, 240 };
    for (auto index = std::size_t { 0 }; index < this->targets.size(); ++index) {
      auto &grid = this->targets[index].view->get_grid();
      grid.clear();
      auto const rows = this->targets[index].final_grid.get_rows();
      for (auto const &shell : this->shells[index]) {
        auto const local = segment(progress, shell.start, shell.start + 0.72);
        if (local <= 0.0) {
          continue;
        }
        auto const count = double(shell.members.size());
        for (auto member = std::size_t { 0 }; member < shell.members.size(); ++member) {
          auto const &home = shell.members[member];
          auto const angle = TAU * double(member) / count + noise(member, index, 7, this->options.seed) * 0.6;
          auto const blast_x = shell.origin_x + std::cos(angle) * shell.radius * (0.6 + 0.6 * noise(member, 0, 8, this->options.seed));
          auto const blast_y = shell.origin_y + std::sin(angle) * shell.radius * 0.5;
          auto mark = home.cell;
          if (local < 0.3) {
            auto const t = ease(Easing::EXPO_OUT, local / 0.3);
            auto const x = home.column;
            auto const y = lerp(double(rows) + 1.0, shell.origin_y, t);
            put_glyph(grid, rounded(lerp(x, shell.origin_x, t)), rounded(y), Char { 'o' }, shell.color);
          } else if (local < 0.55) {
            auto const t = ease(Easing::CIRC_OUT, (local - 0.3) / 0.25);
            auto const x = lerp(shell.origin_x, blast_x, t);
            auto const y = lerp(shell.origin_y, blast_y, t);
            put_glyph(grid, rounded(x), rounded(y), Char { '*' }, mix_color(shell.color, BRIGHT, 0.6));
          } else {
            auto const t = ease(Easing::QUART_IN_OUT, (local - 0.55) / 0.45);
            auto const control_x = blast_x;
            auto const control_y = -1.0;
            auto const x = (1 - t) * (1 - t) * blast_x + 2 * (1 - t) * t * control_x + t * t * home.column;
            auto const y = (1 - t) * (1 - t) * blast_y + 2 * (1 - t) * t * control_y + t * t * home.row;
            if (mark.foreground) {
              mark.foreground = mix_color(mix_color(shell.color, BRIGHT, 0.4), *mark.foreground, t);
            }
            put_cell(grid, rounded(x), rounded(y), mark);
          }
          if (local >= 1.0) {
            put_cell(grid, home.column, home.row, home.cell);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// rain

class RainEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  RainEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const RAIN_SYMBOLS = std::vector<Char> { Char { 'o' }, Char { '.' }, Char { ',' }, Char { '*' }, Char { '|' } };
    static auto const RAIN_COLORS = std::vector<Color> { { 0, 49, 92 }, { 0, 76, 143 }, { 0, 117, 219 }, { 63, 145, 217 }, { 120, 185, 242 }, { 154, 200, 245 } };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        auto const row_rank = rows > 1 ? double(row) / double(rows - 1) : 0.0;
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const delay = row_rank * 0.2;
          auto const fall_end = delay + 0.45;
          auto const symbol = RAIN_SYMBOLS[std::min(RAIN_SYMBOLS.size() - 1, std::size_t(noise(column, row, 1, this->options.seed) * double(RAIN_SYMBOLS.size())))];
          auto const color = RAIN_COLORS[std::min(RAIN_COLORS.size() - 1, std::size_t(noise(column, row, 2, this->options.seed) * double(RAIN_COLORS.size())))];
          if (progress < fall_end) {
            auto const t = ease(Easing::QUART_IN, segment(progress, delay, fall_end));
            put_glyph(grid, column, rounded(lerp(0.0, row, t)), symbol, color);
          } else {
            auto const fade = ease(Easing::QUAD_OUT, segment(progress, fall_end, fall_end + 0.25));
            auto mark = cell;
            if (mark.foreground) {
              mark.foreground = mix_color(color, *mark.foreground, fade);
            }
            put_cell(grid, column, row, mark);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// rings

class RingsEffect final: public TextGridEffect {
  struct Member {
    GridCell home;
    double base_angle = 0;
    double speed = 1;
    double start_x = 0;
    double start_y = 0;
    double radius_x = 1;
    double radius_y = 0.5;
    int ring = 0;
  };

  struct TargetState {
    std::vector<Member> members;
    double center_x = 0;
    double center_y = 0;
  };

  CellEffectOptions options;
  std::vector<TargetState> states;

public:
  RingsEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
    for (auto const &target : this->targets) {
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto cells = collect_cells(target.final_grid);
      auto state = TargetState { };
      state.center_x = double(columns - 1) / 2.0;
      state.center_y = double(rows - 1) / 2.0;
      auto const max_x = std::max(1.0, double(columns - 1) * 0.42);
      auto const max_y = std::max(1.0, double(rows - 1) * 0.42);
      for (auto const &cell : cells) {
        auto member = Member { };
        member.home = cell;
        member.ring = std::min(2, int(noise(cell.column, cell.row, 1, this->options.seed) * 3.0));
        auto const scale = double(member.ring + 1) / 3.0;
        member.radius_x = max_x * scale;
        member.radius_y = std::max(0.4, max_y * scale * 0.5);
        member.speed = (member.ring % 2 == 0 ? 1.0 : -1.0) * (1.0 + 0.35 * double(member.ring));
        member.start_x = noise(cell.column, cell.row, 2, this->options.seed) * std::max(1, columns - 1);
        member.start_y = noise(cell.column, cell.row, 3, this->options.seed) * std::max(1, rows - 1);
        state.members.push_back(member);
      }
      auto counters = std::array<int, 3> { 0, 0, 0 };
      auto totals = std::array<int, 3> { 0, 0, 0 };
      for (auto const &member : state.members) {
        ++totals[std::size_t(member.ring)];
      }
      for (auto &member : state.members) {
        auto &slot = counters[std::size_t(member.ring)];
        member.base_angle = TAU * double(slot) / double(std::max(1, totals[std::size_t(member.ring)]));
        ++slot;
      }
      this->states.push_back(std::move(state));
    }
  }

  void apply(double progress) override {
    static auto const RING_COLORS = std::vector<Color> { { 171, 72, 255 }, { 231, 178, 178 }, { 255, 254, 189 } };
    for (auto index = std::size_t { 0 }; index < this->targets.size(); ++index) {
      auto &grid = this->targets[index].view->get_grid();
      grid.clear();
      auto const &state = this->states[index];
      auto ring_position = [&](Member const &member, double at) {
        auto const angle = member.base_angle + member.speed * at * TAU * 2.0;
        return std::pair { state.center_x + std::cos(angle) * member.radius_x, state.center_y + std::sin(angle) * member.radius_y };
      };
      for (auto const &member : state.members) {
        auto const color = RING_COLORS[std::size_t(member.ring)];
        auto mark = member.home.cell;
        mark.foreground = color;
        if (progress < 0.25) {
          auto const t = ease(Easing::CUBIC_OUT, progress / 0.25);
          auto const [ring_x, ring_y] = ring_position(member, progress);
          put_cell(grid, rounded(lerp(member.start_x, ring_x, t)), rounded(lerp(member.start_y, ring_y, t)), mark);
        } else if (progress < 0.7) {
          auto const [ring_x, ring_y] = ring_position(member, progress);
          put_cell(grid, rounded(ring_x), rounded(ring_y), mark);
        } else {
          auto const t = ease(Easing::CUBIC_IN_OUT, segment(progress, 0.7, 1.0));
          auto const [ring_x, ring_y] = ring_position(member, 0.7);
          auto moved = member.home.cell;
          if (member.home.cell.foreground) {
            moved.foreground = mix_color(color, *member.home.cell.foreground, t);
          }
          put_cell(grid, rounded(lerp(ring_x, member.home.column, t)), rounded(lerp(ring_y, member.home.row, t)), moved);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// spray

class SprayEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  SprayEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      double origin_x = double(columns - 1) / 2.0;
      double origin_y = double(rows - 1) / 2.0;
      switch (this->options.order) {
      case Order::LEFT_TO_RIGHT:
        origin_x = 0;
        break;
      case Order::RIGHT_TO_LEFT:
        origin_x = double(columns - 1);
        break;
      case Order::TOP_TO_BOTTOM:
        origin_y = 0;
        break;
      case Order::BOTTOM_TO_TOP:
        origin_y = double(rows - 1);
        break;
      case Order::DIAGONAL_TOP_LEFT:
        origin_x = 0;
        origin_y = 0;
        break;
      case Order::DIAGONAL_TOP_RIGHT:
        origin_x = double(columns - 1);
        origin_y = 0;
        break;
      case Order::DIAGONAL_BOTTOM_LEFT:
        origin_x = 0;
        origin_y = double(rows - 1);
        break;
      case Order::DIAGONAL_BOTTOM_RIGHT:
        origin_x = double(columns - 1);
        origin_y = double(rows - 1);
        break;
      default:
        break;
      }
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const delay = noise(column, row, 1, this->options.seed) * 0.2;
          auto const t = ease(Easing::EXPO_OUT, segment(progress, delay, delay + 0.75));
          auto const dx = double(column) - origin_x;
          auto const dy = double(row) - origin_y;
          auto const bulge = std::sin(t * 3.14159265358979323846) * (noise(column, row, 2, this->options.seed) - 0.5) * 6.0;
          auto const length = std::max(1.0, std::sqrt(dx * dx + dy * dy));
          auto const x = origin_x + dx * t - dy / length * bulge;
          auto const y = origin_y + dy * t + dx / length * bulge * 0.5;
          put_cell(grid, rounded(x), rounded(y), cell);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// swarm

class SwarmEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  SwarmEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const SWARM_COLORS = std::vector<Color> { { 49, 185, 0 }, { 0, 200, 150 }, { 140, 220, 60 } };
    constexpr auto FLASH = Color { 255, 255, 190 };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const center_x = double(columns - 1) / 2.0;
      auto const center_y = double(rows - 1) / 2.0;
      auto const radius_x = std::max(1.0, double(columns) * 0.3);
      auto const radius_y = std::max(1.0, double(rows) * 0.3);
      auto member_position = [&](int column, int row, double at) {
        auto const swarm = std::min(2, int(noise(column, row, 1, this->options.seed) * 3.0));
        auto const phase = double(swarm) * TAU / 3.0;
        auto const swarm_x = center_x + std::cos(at * TAU * 1.5 + phase) * radius_x;
        auto const swarm_y = center_y + std::sin(at * TAU * 2.0 + phase * 1.7) * radius_y;
        auto const angle = at * TAU * 2.0 + noise(column, row, 2, this->options.seed) * TAU;
        auto const radius = 0.6 + noise(column, row, 3, this->options.seed) * 2.2;
        return std::pair { swarm_x + std::cos(angle) * radius, swarm_y + std::sin(angle) * radius * 0.5 };
      };
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const swarm = std::min(2, int(noise(column, row, 1, this->options.seed) * 3.0));
          auto const settle = 0.55 + 0.1 * double(swarm);
          auto const color = SWARM_COLORS[std::size_t(swarm)];
          auto mark = cell;
          if (progress < settle) {
            auto const [x, y] = member_position(column, row, progress);
            mark.foreground = noise(column, row, 9, this->options.seed) > 0.82 ? FLASH : color;
            put_cell(grid, rounded(x), rounded(y), mark);
          } else {
            auto const t = ease(Easing::CUBIC_IN_OUT, segment(progress, settle, 1.0));
            auto const [from_x, from_y] = member_position(column, row, settle);
            if (cell.foreground) {
              mark.foreground = mix_color(color, *cell.foreground, t);
            }
            put_cell(grid, rounded(lerp(from_x, column, t)), rounded(lerp(from_y, row, t)), mark);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// crumble

class CrumbleEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  CrumbleEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    constexpr auto DUST = Color { 160, 160, 160 };
    constexpr auto DARK_DUST = Color { 90, 90, 90 };
    static auto const DUST_SYMBOLS = std::vector<Char> { Char { '.' }, Char { ',' }, Char { '\'' }, Char { U'\x00B7' } };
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
          auto const spread = 1.5 + 2.5 * noise(column, row, 1, this->options.seed);
          auto const drift = (noise(column, row, 2, this->options.seed) - 0.5) * 4.0;
          auto const dust_symbol = DUST_SYMBOLS[std::size_t(noise(column, row, 3, this->options.seed) * double(DUST_SYMBOLS.size())) % DUST_SYMBOLS.size()];
          if (progress < 0.22) {
            auto const t = progress / 0.22;
            auto mark = cell;
            if (mark.foreground) {
              mark.foreground = mix_color(*mark.foreground, DUST, t);
            }
            put_cell(grid, column, row, mark);
          } else if (progress < 0.55) {
            auto const t = (progress - 0.22) / 0.33;
            auto const x = double(column) + drift * t;
            auto const y = double(row) + spread * t;
            put_glyph(grid, rounded(x), rounded(y), dust_symbol, mix_color(DUST, DARK_DUST, t));
          } else if (progress < 0.75) {
            auto const t = (progress - 0.55) / 0.2;
            auto const x = double(column) + drift * (1.0 + std::sin(t * 3.0) * 0.3);
            auto const y = lerp(double(row) + spread, -2.0, ease(Easing::QUAD_IN, t));
            put_glyph(grid, rounded(x), rounded(y), dust_symbol, DARK_DUST);
          } else {
            auto const t = ease(Easing::BOUNCE_OUT, segment(progress, 0.75, 1.0));
            auto mark = cell;
            if (mark.foreground) {
              mark.foreground = mix_color(DUST, *mark.foreground, clamp01(t * 1.2));
            }
            put_cell(grid, column, rounded(lerp(double(row) - 1.5, double(row), t)), mark);
          }
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// blackhole

class BlackholeEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  BlackholeEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    constexpr auto CORE = Color { 255, 255, 255 };
    static auto const STAR_COLORS = std::vector<Color> { { 255, 204, 13 }, { 255, 115, 38 }, { 255, 25, 77 }, { 191, 38, 105 }, { 112, 42, 140 }, { 4, 157, 191 } };
    static auto const STAR_SYMBOLS = std::vector<Char> { Char { '*' }, Char { '.' }, Char { '+' }, Char { U'\x00B7' } };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const center_x = double(columns - 1) / 2.0;
      auto const center_y = double(rows - 1) / 2.0;
      auto const max_radius = std::max(1.0, std::sqrt(center_x * center_x + (center_y * 2.0) * (center_y * 2.0)));
      auto const star_count = std::min(160, std::max(30, (columns * rows) / 10));
      auto draw_galaxy = [&](double spread, bool inward) {
        for (auto k = 0; k < star_count; ++k) {
          auto const angle0 = noise(k, 0, 1, this->options.seed) * TAU;
          auto const base_radius = (0.15 + 0.85 * noise(k, 0, 2, this->options.seed)) * max_radius;
          auto const radius = base_radius * spread;
          auto const angle = angle0 + progress * 14.0 + (inward ? 0.0 : progress * 10.0);
          auto const x = center_x + std::cos(angle) * radius;
          auto const y = center_y + std::sin(angle) * radius * 0.5;
          auto const symbol = STAR_SYMBOLS[std::size_t(k) % STAR_SYMBOLS.size()];
          auto const color = STAR_COLORS[std::size_t(k) % STAR_COLORS.size()];
          put_glyph(grid, rounded(x), rounded(y), symbol, color);
        }
      };
      if (progress < 0.3) {
        draw_galaxy(1.0 - ease(Easing::CUBIC_IN, progress / 0.3), true);
        continue;
      }
      if (progress < 0.65) {
        auto const collapse = progress < 0.55 ? 1.0 - clamp01((progress - 0.3) / 0.25) * 0.7 : 0.3;
        draw_galaxy(0.35 * collapse, true);
        for (auto row = 0; row < rows; ++row) {
          for (auto column = 0; column < columns; ++column) {
            auto const &cell = target.final_grid.at(column, row);
            if (cell.is_empty()) {
              continue;
            }
            if (progress >= 0.55) {
              continue;
            }
            auto const t = ease(Easing::QUAD_IN, clamp01((progress - 0.3) / 0.25));
            auto const dx = double(column) - center_x;
            auto const dy = double(row) - center_y;
            auto const spin = t * 4.0;
            auto const cos = std::cos(spin);
            auto const sin = std::sin(spin);
            auto const x = center_x + (dx * cos - dy * sin) * (1.0 - t);
            auto const y = center_y + (dx * sin + dy * cos) * (1.0 - t);
            auto mark = cell;
            if (mark.foreground) {
              mark.foreground = mix_color(*mark.foreground, CORE, clamp01(t * 1.2));
            }
            put_cell(grid, rounded(x), rounded(y), mark);
          }
        }
        put_glyph(grid, rounded(center_x), rounded(center_y), Char { U'\x2588' }, CORE);
        put_glyph(grid, rounded(center_x) - 1, rounded(center_y), Char { U'\x2592' }, Color { 170, 170, 170 });
        put_glyph(grid, rounded(center_x) + 1, rounded(center_y), Char { U'\x2592' }, Color { 170, 170, 170 });
        continue;
      }
      auto const t = ease(Easing::EXPO_OUT, clamp01((progress - 0.65) / 0.35));
      if (progress < 0.85) {
        draw_galaxy(0.3 + t * 0.8, false);
      }
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const dx = double(column) - center_x;
          auto const dy = double(row) - center_y;
          auto const x = center_x + dx * t;
          auto const y = center_y + dy * t;
          auto mark = cell;
          if (mark.foreground) {
            mark.foreground = mix_color(CORE, *mark.foreground, t);
          }
          put_cell(grid, rounded(x), rounded(y), mark);
        }
      }
    }
  }
};

// ---------------------------------------------------------------------------
// orbittingvolley

class OrbittingVolleyEffect final: public TextGridEffect {
  CellEffectOptions options;

public:
  OrbittingVolleyEffect(EffectRequest const &request, CellEffectOptions options) :
      TextGridEffect(request), options(options) {
  }

  void apply(double progress) override {
    static auto const LAUNCHER_COLORS = std::vector<Color> { { 255, 110, 180 }, { 110, 220, 255 }, { 255, 220, 110 }, { 140, 255, 160 } };
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      grid.clear();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      auto const center_x = double(columns - 1) / 2.0;
      auto const center_y = double(rows - 1) / 2.0;
      auto perimeter = [&](double t) {
        auto side = int(std::floor(t)) % 4;
        if (side < 0) {
          side += 4;
        }
        auto const fraction = t - std::floor(t);
        switch (side) {
        case 0:
          return std::pair { fraction * double(std::max(1, columns - 1)), 0.0 };
        case 1:
          return std::pair { double(std::max(0, columns - 1)), fraction * double(std::max(1, rows - 1)) };
        case 2:
          return std::pair { (1.0 - fraction) * double(std::max(1, columns - 1)), double(std::max(0, rows - 1)) };
        default:
          return std::pair { 0.0, (1.0 - fraction) * double(std::max(1, rows - 1)) };
        }
      };
      if (progress < 1.0) {
        for (auto launcher = 0; launcher < 4; ++launcher) {
          auto const [x, y] = perimeter(double(launcher) + progress * 2.0);
          put_glyph(grid, rounded(x), rounded(y), Char { U'\x25C6' }, LAUNCHER_COLORS[std::size_t(launcher)]);
        }
      }
      if (progress <= 0.0) {
        continue;
      }
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &cell = target.final_grid.at(column, row);
          if (cell.is_empty()) {
            continue;
          }
          auto const dx = double(column) - center_x;
          auto const dy = double(row) - center_y;
          auto const ring_rank = clamp01(std::sqrt(dx * dx / std::max(1.0, center_x * center_x) + dy * dy / std::max(1.0, center_y * center_y)) / 1.41421356);
          auto const delay = ring_rank * 0.55;
          auto const t = ease(Easing::CUBIC_IN_OUT, segment(progress, delay, delay + 0.42));
          if (t <= 0.0) {
            continue;
          }
          // The side nearest the character's home position fires it.
          auto const distances = std::array { double(row), double(columns - 1 - column), double(rows - 1 - row), double(column) };
          auto const side = int(std::min_element(distances.begin(), distances.end()) - distances.begin());
          auto const [start_x, start_y] = perimeter(double(side) + delay * 2.0);
          auto const to_x = double(column) - start_x;
          auto const to_y = double(row) - start_y;
          auto const length = std::max(1.0, std::sqrt(to_x * to_x + to_y * to_y));
          auto const bulge = std::sin(t * 3.14159265358979323846) * 1.2;
          auto const x = start_x + to_x * t - to_y / length * bulge;
          auto const y = start_y + to_y * t + to_x / length * bulge * 0.5;
          auto mark = cell;
          auto const color = LAUNCHER_COLORS[std::size_t(side)];
          if (cell.foreground) {
            mark.foreground = mix_color(color, *cell.foreground, t);
          }
          put_cell(grid, rounded(x), rounded(y), mark);
        }
      }
    }
  }
};

}

std::unique_ptr<Effect> make_bouncyballs(EffectRequest const &request) {
  auto effect = std::make_unique<BouncyBallsEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_bubbles(EffectRequest const &request) {
  auto effect = std::make_unique<BubblesEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_fireworks(EffectRequest const &request) {
  auto effect = std::make_unique<FireworksEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_rain(EffectRequest const &request) {
  auto effect = std::make_unique<RainEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_rings(EffectRequest const &request) {
  auto effect = std::make_unique<RingsEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_spray(EffectRequest const &request) {
  auto effect = std::make_unique<SprayEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_swarm(EffectRequest const &request) {
  auto effect = std::make_unique<SwarmEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_crumble(EffectRequest const &request) {
  auto effect = std::make_unique<CrumbleEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_blackhole(EffectRequest const &request) {
  auto effect = std::make_unique<BlackholeEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

std::unique_ptr<Effect> make_orbittingvolley(EffectRequest const &request) {
  auto effect = std::make_unique<OrbittingVolleyEffect>(request, effect_options<CellEffectOptions>(request));
  return effect->empty() ? nullptr : std::move(effect);
}

}
