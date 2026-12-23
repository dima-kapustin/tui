#include "EffectKit.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace tui::effects::detail {

namespace {

class WipeEffect final: public TextGridEffect {
  WipeOptions options;

public:
  WipeEffect(EffectRequest const &request, WipeOptions options) :
      TextGridEffect(request), options(std::move(options)) {
  }

  void apply(double progress) override {
    auto const edge = std::clamp(this->options.edge, 0.001, 1.0);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &final_cell = target.final_grid.at(column, row);
          auto &cell = grid.at(column, row);
          if (final_cell.is_empty()) {
            cell = EffectCell { };
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const start = rank * (1.0 - edge);
          auto const u = clamp01((progress - start) / edge);
          if (u <= 0.0) {
            cell = EffectCell { };
          } else if (u >= 1.0) {
            cell = final_cell;
          } else {
            cell = final_cell;
            cell.glyph = this->options.ramp.at(u);
          }
        }
      }
    }
  }
};

class SweepEffect final: public TextGridEffect {
  SweepOptions options;

public:
  SweepEffect(EffectRequest const &request, SweepOptions options) :
      TextGridEffect(request), options(std::move(options)) {
  }

  void apply(double progress) override {
    auto const edge = std::clamp(this->options.edge, 0.001, 1.0);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &final_cell = target.final_grid.at(column, row);
          auto &cell = grid.at(column, row);
          if (final_cell.is_empty()) {
            cell = EffectCell { };
            continue;
          }
          if (progress < 0.5) {
            auto const t = clamp01(progress / 0.5);
            auto const rank = order_rank(this->options.first_order, column, row, columns, rows, this->options.seed);
            auto const start = rank * (1.0 - edge);
            auto const u = clamp01((t - start) / edge);
            if (u <= 0.0) {
              cell = EffectCell { };
              continue;
            }
            cell = final_cell;
            if (final_cell.foreground) {
              cell.foreground = this->options.reveal_color;
            }
            if (u < 1.0) {
              cell.glyph = this->options.ramp.at(u);
            }
          } else {
            auto const t = clamp01((progress - 0.5) / 0.5);
            auto const rank = order_rank(this->options.second_order, column, row, columns, rows, this->options.seed);
            auto const start = rank * (1.0 - edge);
            auto const u = clamp01((t - start) / edge);
            cell = final_cell;
            if (final_cell.foreground) {
              if (u <= 0.0) {
                cell.foreground = this->options.reveal_color;
              } else if (u < 1.0) {
                cell.foreground = mix_color(this->options.reveal_color, *final_cell.foreground, u);
              }
            }
          }
        }
      }
    }
  }
};

Char cipher_glyph(DecryptOptions const &options, int column, int row, std::uint64_t frame, Char final_glyph) {
  if (options.cipher_symbols.empty()) {
    return final_glyph;
  }
  auto const value = cell_noise(column, row, frame, options.seed ^ 0xA5A5A5A5A5A5A5A5ULL);
  auto const index = std::min(options.cipher_symbols.size() - 1, std::size_t(value * double(options.cipher_symbols.size())));
  return options.cipher_symbols[index];
}

std::optional<Color> cipher_foreground(DecryptOptions const &options, int column, int row, std::uint64_t frame, std::optional<Color> final_foreground) {
  if (options.cipher_colors.empty()) {
    return final_foreground;
  }
  auto const value = cell_noise(column, row, frame, options.seed);
  auto const index = std::min(options.cipher_colors.size() - 1, std::size_t(value * double(options.cipher_colors.size())));
  return options.cipher_colors[index];
}

class DecryptEffect final: public TextGridEffect {
  DecryptOptions options;

public:
  DecryptEffect(EffectRequest const &request, DecryptOptions options) :
      TextGridEffect(request), options(std::move(options)) {
  }

  void apply(double progress) override {
    constexpr auto TYPING_END = 0.35;
    auto const frame = std::uint64_t(std::max(0.0, progress) * 120.0);
    for (auto &target : this->targets) {
      auto &grid = target.view->get_grid();
      auto const columns = target.final_grid.get_columns();
      auto const rows = target.final_grid.get_rows();
      for (auto row = 0; row < rows; ++row) {
        for (auto column = 0; column < columns; ++column) {
          auto const &final_cell = target.final_grid.at(column, row);
          auto &cell = grid.at(column, row);
          if (final_cell.is_empty()) {
            cell = EffectCell { };
            continue;
          }
          auto const rank = order_rank(this->options.order, column, row, columns, rows, this->options.seed);
          auto const scramble = [&] {
            cell = final_cell;
            cell.glyph = cipher_glyph(this->options, column, row, frame, final_cell.glyph);
            cell.foreground = cipher_foreground(this->options, column, row, frame, final_cell.foreground);
          };
          if (progress < TYPING_END) {
            auto const t = clamp01(progress / TYPING_END);
            auto const start = rank * 0.75;
            auto const u = clamp01((t - start) / 0.25);
            if (u <= 0.0) {
              cell = EffectCell { };
            } else if (u < 1.0) {
              cell = final_cell;
              cell.glyph = this->options.typing_ramp.at(u);
              cell.foreground = cipher_foreground(this->options, column, row, frame, final_cell.foreground);
            } else {
              scramble();
            }
          } else {
            auto const t = clamp01((progress - TYPING_END) / (1.0 - TYPING_END));
            auto const settle = 0.1 + 0.9 * rank;
            if (t >= settle) {
              cell = final_cell;
            } else {
              scramble();
            }
          }
        }
      }
    }
  }
};

}

std::unique_ptr<Effect> make_wipe(EffectRequest const &request) {
  auto effect = std::make_unique<WipeEffect>(request, effect_options<WipeOptions>(request));
  if (effect->empty()) {
    return nullptr;
  }
  return effect;
}

std::unique_ptr<Effect> make_sweep(EffectRequest const &request) {
  auto effect = std::make_unique<SweepEffect>(request, effect_options<SweepOptions>(request));
  if (effect->empty()) {
    return nullptr;
  }
  return effect;
}

std::unique_ptr<Effect> make_decrypt(EffectRequest const &request) {
  auto effect = std::make_unique<DecryptEffect>(request, effect_options<DecryptOptions>(request));
  if (effect->empty()) {
    return nullptr;
  }
  return effect;
}

}

namespace tui::effects {

std::shared_ptr<EffectPlugin> create_wipe_plugin() {
  return std::make_shared<detail::FunctionPlugin>("wipe", &detail::make_wipe);
}

std::shared_ptr<EffectPlugin> create_sweep_plugin() {
  return std::make_shared<detail::FunctionPlugin>("sweep", &detail::make_sweep);
}

std::shared_ptr<EffectPlugin> create_decrypt_plugin() {
  return std::make_shared<detail::FunctionPlugin>("decrypt", &detail::make_decrypt);
}

}
