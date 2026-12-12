// The Value column's renderer: every value starts at one indent, and a color
// row fills the leading slot with the color its text names.

#include "ThemeEditors.h"

#include <tui++/CellValue.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Table.h>
#include <tui++/terminal/Terminal.h>

#include <algorithm>
#include <cassert>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tui;

struct Fill {
  int x;
  int y;
  int width;
  int height;
  std::optional<Color> color;
};

// Records the primitives the renderer paints and the color it paints them in.
class PaintRecorder: public Graphics {
public:
  std::vector<std::pair<std::string, int>> texts;
  std::vector<Fill> fills;

  std::unique_ptr<Graphics> create(int, int, int, int) override {
    return { };
  }
  void clip_rect(int, int, int, int) override {
  }
  void draw_char(Char const &, int, int, std::optional<Attributes> const &) override {
  }
  void draw_hline(int, int, int, std::optional<Attributes> const &) override {
  }
  void draw_rect(int, int, int, int) override {
  }
  void draw_rounded_rect(int, int, int, int) override {
  }
  void draw_string(std::string_view str, int x, int, std::optional<Attributes> const &) override {
    if (not str.empty()) {
      this->texts.emplace_back(std::string(str), x);
    }
  }
  void draw_vline(int, int, int, std::optional<Attributes> const &) override {
  }
  void fill_rect(int x, int y, int width, int height) override {
    this->fills.push_back({ x, y, width, height, this->background });
  }
  void blend_rect(int, int, int, int, Color const &, double) override {
  }
  Rectangle get_clip_rect() const override {
    return { 0, 0, 1024, 1024 };
  }
  void set_clip_rect(Rectangle const &) override {
  }
  bool hit_clip_rect(int, int, int, int) const override {
    return true;
  }
  std::optional<Color> const &get_foreground_color() const override {
    return this->foreground;
  }
  void set_foreground_color(std::optional<Color> const &color) override {
    this->foreground = color;
  }
  std::optional<Color> const &get_background_color() const override {
    return this->background;
  }
  void set_background_color(std::optional<Color> const &color) override {
    this->background = color;
  }
  Font get_font() const override {
    return { };
  }
  void set_font(Font const &) override {
  }
  Stroke get_stroke() const override {
    return Stroke::LIGHT;
  }
  void set_stroke(Stroke) override {
  }
  void translate(int, int) override {
  }

private:
  std::optional<Color> foreground;
  std::optional<Color> background;
};

void test_value_cell_paint() {
  terminal.set_type("text");
  auto table = make_component<Table>();
  auto renderer = editor::ThemeValueCellRenderer { };
  auto text_x = table->get_cell_text_x(0, 1);
  auto swatch = std::max(1, table->get_cell_width());
  auto start = text_x + swatch + 1;

  auto paint = [&](PaintRecorder &recorder, CellValue const &value, std::string_view text) {
    auto context = TableCellContext { *table, { 0, 0, 24, 1 }, text_x, 22, 0, 1, value, text, false, false };
    renderer.paint_cell(recorder, context);
  };

  // A color row fills the slot on the cell's single row and starts its text
  // after it.
  auto color_value = CellValue("#e0e000");
  auto color_cell = PaintRecorder { };
  paint(color_cell, color_value, "#e0e000");
  assert(color_cell.fills.size() == 1);
  assert(color_cell.fills[0].x == text_x and color_cell.fills[0].y == 0);
  assert(color_cell.fills[0].width == swatch and color_cell.fills[0].height == 1);
  assert((color_cell.fills[0].color == Color { 0xe0, 0xe0, 0x00 }));
  assert(color_cell.texts.size() == 1);
  assert(color_cell.texts[0] == std::make_pair(std::string("#e0e000"), start));

  // A plain value leaves the slot blank and uses the same indent.
  auto plain_value = CellValue("LIGHT");
  auto plain_cell = PaintRecorder { };
  paint(plain_cell, plain_value, "LIGHT");
  assert(plain_cell.fills.empty());
  assert(plain_cell.texts.size() == 1);
  assert(plain_cell.texts[0] == std::make_pair(std::string("LIGHT"), start));

  // A reference draws its colon in the slot and its name on the shared
  // indent, where plain values and color text start.
  auto reference_value = CellValue(": LineBorder");
  auto reference_cell = PaintRecorder { };
  paint(reference_cell, reference_value, ": LineBorder");
  assert(reference_cell.fills.empty());
  assert(reference_cell.texts.size() == 2);
  assert(reference_cell.texts[0] == std::make_pair(std::string(":"), text_x));
  assert(reference_cell.texts[1] == std::make_pair(std::string("LineBorder"), start));

  // A block with no named base and no text paints only the blank slot.
  auto none_value = CellValue();
  auto blank_cell = PaintRecorder { };
  paint(blank_cell, none_value, "");
  assert(blank_cell.fills.empty());
  assert(blank_cell.texts.empty());
}

}

void test_ValueCellPaint() {
  test_value_cell_paint();
}
