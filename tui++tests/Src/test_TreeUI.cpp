// Exercises the tree's look-and-feel wiring: the text theme's Tree defaults,
// both backends' renderer factories, the properties a Tree installs from the
// theme, and a text-backend paint of the guides, handles and node texts.
#include <tui++/tree/DefaultMutableTreeNode.h>
#include <tui++/tree/DefaultTreeModel.h>
#include <tui++/Frame.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/Tree.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TreeUI.h>
#include <tui++/lookandfeel/sixel/SixelLookAndFeel.h>
#include <tui++/lookandfeel/sixel/SixelTreeUI.h>
#include <tui++/lookandfeel/text/TextLookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

// Captures the guide primitives instead of painting them, so a tall row's
// glyphs and pixel lines can be checked line by line.
class GuideRecorder: public Graphics {
public:
  std::set<std::pair<int, int>> glyphs;
  std::vector<std::tuple<int, int, int>> lines;
  std::vector<std::tuple<int, int, int>> rules;

  std::unique_ptr<Graphics> create(int, int, int, int) override {
    return { };
  }
  void clip_rect(int, int, int, int) override {
  }
  void draw_char(Char const &c, int x, int y, std::optional<Attributes> const &) override {
    if (c.get_code() == Symbols::VERTICAL_LIGHT.get_code()) {
      this->glyphs.emplace(x, y);
    }
  }
  void draw_hline(int x, int y, int length, std::optional<Attributes> const &) override {
    this->rules.emplace_back(x, y, length);
  }
  void draw_rect(int, int, int, int) override {
  }
  void draw_rounded_rect(int, int, int, int) override {
  }
  void draw_string(std::string_view, int, int, std::optional<Attributes> const &) override {
  }
  void draw_vline(int x, int y, int length, std::optional<Attributes> const &) override {
    this->lines.emplace_back(x, y, length);
  }
  void fill_rect(int, int, int, int) override {
  }
  void blend_rect(int, int, int, int, Color const &, double) override {
  }
  Rectangle get_clip_rect() const override {
    return { };
  }
  void set_clip_rect(Rectangle const &) override {
  }
  bool hit_clip_rect(int, int, int, int) const override {
    return true;
  }
  std::optional<Color> const &get_foreground_color() const override {
    return this->color;
  }
  void set_foreground_color(std::optional<Color> const &value) override {
    this->color = value;
  }
  std::optional<Color> const &get_background_color() const override {
    return this->color;
  }
  void set_background_color(std::optional<Color> const &) override {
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
  std::optional<Color> color;
};

bool has_line(GuideRecorder const &recorder, int x, int y, int length) {
  for (auto const &[line_x, line_y, line_length] : recorder.lines) {
    if (line_x == x and line_y == y and line_length == length) {
      return true;
    }
  }
  return false;
}

bool has_rule(GuideRecorder const &recorder, int x, int y, int length) {
  for (auto const &[rule_x, rule_y, rule_length] : recorder.rules) {
    if (rule_x == x and rule_y == y and rule_length == length) {
      return true;
    }
  }
  return false;
}

void test_tall_row_guides() {
  // A tall row keeps its guides live on every line, not only on the first:
  //   - a node with a next sibling keeps its elbow vertical down the row,
  //   - an expanded node's child column starts below the handle line,
  //   - a descendant's ancestor column spans the whole row.
  auto root = make_tree_node("root");
  auto branch = make_tree_node("branch");
  auto leaf = make_tree_node("leaf");
  branch->add(leaf);
  root->add(branch);
  root->add(make_tree_node("sibling"));

  auto const indent = 2;
  auto const cell = 1;
  auto const line = 2;
  auto const height = 3 * line;
  auto const bounds = Rectangle { 0, 0, 20, height };

  auto expanded = GuideRecorder { };
  laf::paint_tree_guides(expanded, branch, 1, bounds, indent, cell, line, true);
  for (auto y = line; y < height; y += line) {
    CHECK((expanded.glyphs.contains({ 0, y })));
    CHECK((expanded.glyphs.contains({ indent, y })));
  }
  CHECK(not(expanded.glyphs.contains({ indent, 0 })));

  auto descendant = GuideRecorder { };
  laf::paint_tree_guides(descendant, leaf, 2, bounds, indent, cell, line, false);
  for (auto y = 0; y < height; y += line) {
    CHECK((descendant.glyphs.contains({ 0, y })));
  }
  CHECK(not(descendant.glyphs.contains({ indent, line })));

  // The elbow sits on the handle line, not the row's middle: a tall row's
  // name and handle stay at the top, so a mid-row elbow would read as the
  // next row's guide.
  auto sixel = GuideRecorder { };
  laf::paint_sixel_tree_guides(sixel, branch, 1, bounds, indent, cell, height, line, true);
  CHECK(has_line(sixel, 0, 0, height));
  CHECK(has_line(sixel, indent, line, height - line));
  CHECK(has_rule(sixel, 0, line / 2, indent));

  auto sixel_descendant = GuideRecorder { };
  laf::paint_sixel_tree_guides(sixel_descendant, leaf, 2, bounds, indent, cell, height, line, false);
  CHECK(has_line(sixel_descendant, 0, 0, height));
  CHECK(has_line(sixel_descendant, indent, 0, line / 2));
  CHECK(has_rule(sixel_descendant, indent, line / 2, indent));
}

void test_TreeUI() {
  terminal.set_type("text");
  test_tall_row_guides();

  auto theme = laf::LookAndFeel::get_current_theme();
  auto background = theme->get<std::optional<Color>>("Tree.BackgroundColor");
  auto foreground = theme->get<std::optional<Color>>("Tree.ForegroundColor");
  CHECK(background.has_value());
  CHECK(foreground.has_value());

  // The selection and guide colors are stored as plain Colors: the optional
  // view proves the values are in the theme, and the plain lookup proves the
  // tree's renderers read them back. The default cannot match the stored
  // color, so that lookup fails when the key held no Color at all.
  auto no_color = [](Color const &color) {
    auto red = uint8_t(color.red() ^ 0xFF);
    return Color { red, color.green(), color.blue() };
  };
  auto selection_background = theme->get<std::optional<Color>>("Tree.SelectionBackgroundColor");
  auto selection_foreground = theme->get<std::optional<Color>>("Tree.SelectionForegroundColor");
  auto inactive_background = theme->get<std::optional<Color>>("Tree.InactiveSelectionBackgroundColor");
  auto inactive_foreground = theme->get<std::optional<Color>>("Tree.InactiveSelectionForegroundColor");
  auto hash = theme->get<std::optional<Color>>("Tree.HashColor");
  CHECK(selection_background.has_value());
  CHECK(selection_foreground.has_value());
  CHECK(inactive_background.has_value());
  CHECK(inactive_foreground.has_value());
  CHECK(hash.has_value());
  CHECK(theme->get<Color>("Tree.SelectionBackgroundColor", no_color(*selection_background)) == *selection_background);
  CHECK(theme->get<Color>("Tree.SelectionForegroundColor", no_color(*selection_foreground)) == *selection_foreground);
  CHECK(theme->get<Color>("Tree.InactiveSelectionBackgroundColor", no_color(*inactive_background)) == *inactive_background);
  CHECK(theme->get<Color>("Tree.InactiveSelectionForegroundColor", no_color(*inactive_foreground)) == *inactive_foreground);
  CHECK(theme->get<Color>("Tree.HashColor", no_color(*hash)) == *hash);

  // Each backend builds its own renderer: the text look-and-feel the
  // character-cell tree, the sixel look-and-feel the pixel tree.
  auto text_ui = laf::TextLookAndFeel { }.create_tree_ui(nullptr);
  CHECK(std::dynamic_pointer_cast<laf::TreeUI>(text_ui));
  CHECK(not std::dynamic_pointer_cast<laf::SixelTreeUI>(text_ui));
  auto sixel_ui = laf::SixelLookAndFeel(Dimension { 16, 32 }).create_tree_ui(nullptr);
  CHECK(std::dynamic_pointer_cast<laf::SixelTreeUI>(sixel_ui));

  // A tree installs the theme's opaque flag and colors through its UI.
  auto tree = make_component<Tree>();
  auto root = make_tree_node("root");
  root->add(make_tree_node("child"));
  tree->set_model(std::make_shared<DefaultTreeModel>(root));
  // make_component already ran update_ui through init; the explicit pass
  // covers re-installation. Tree hides its override, so call through the
  // base declaration, which reaches the protected override and re-installs
  // the UI.
  static_cast<Component &>(*tree).update_ui();

  CHECK(tree->is_opaque());
  CHECK(tree->get_background_color() == background);
  CHECK(tree->get_foreground_color() == foreground);

  // The text renderer paints the guides, the handles and the node texts. The
  // capture follows test_TextAreaCaret: show a real window tree, re-emit it,
  // and inspect the escape stream before the frame is hidden.
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);

  // root (expanded by the model)
  //   branch (expanded)
  //     leaf
  //   sibling (collapsed, has a child)
  auto paint_tree = make_component<Tree>();
  auto paint_root = make_tree_node("root");
  auto paint_branch = make_tree_node("branch");
  auto paint_sibling = make_tree_node("sibling");
  paint_branch->add(make_tree_node("leaf"));
  paint_sibling->add(make_tree_node("hidden"));
  paint_root->add(paint_branch);
  paint_root->add(paint_sibling);
  paint_tree->set_model(std::make_shared<DefaultTreeModel>(paint_root));
  paint_tree->set_expanded(paint_branch, true);
  pane->set_viewport_view(paint_tree);

  frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  frame->set_visible(false);
  std::cout.rdbuf(old_cout);

  auto emitted = capture.str();
  auto glyph = [](Char const &c) {
    return std::string { std::string_view(c) };
  };
  for (auto text : { "root", "branch", "leaf", "sibling" }) {
    CHECK(emitted.find(text) != std::string::npos);
  }
  CHECK(emitted.find(glyph(Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK)) != std::string::npos);
  CHECK(emitted.find(glyph(Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK)) != std::string::npos);
  CHECK(emitted.find(glyph(Symbols::VERTICAL_LIGHT)) != std::string::npos);
  CHECK(emitted.find(glyph(Symbols::T_LEFT_LIGHT)) != std::string::npos or
      emitted.find(glyph(Symbols::UP_AND_RIGHT_LIGHT)) != std::string::npos);

  // A wrapped tree paints every wrapped line in the taller row, and a running
  // ancestor guide still reaches the row's later lines.
  auto wrap_capture = std::ostringstream { };
  auto *wrap_old_cout = std::cout.rdbuf(wrap_capture.rdbuf());

  auto wrap_frame = make_component<Frame>();
  wrap_frame->set_size( { 24, 10 });
  auto wrap_pane = make_component<ScrollPane>();
  wrap_frame->add(wrap_pane);

  // root (expanded)
  //   outer (expanded)
  //     long (wraps; its root-to-outer column keeps a vertical guide)
  //   sibling
  auto wrap_tree = make_component<Tree>();
  wrap_tree->set_line_wrap(true);
  auto wrap_root = make_tree_node("root");
  auto wrap_outer = make_tree_node("outer");
  auto wrap_long = make_tree_node("alpha " + std::string(30, 'x') + " omega");
  wrap_long->add(make_tree_node("hidden"));
  wrap_outer->add(wrap_long);
  wrap_root->add(wrap_outer);
  wrap_root->add(make_tree_node("sibling"));
  wrap_tree->set_model(std::make_shared<DefaultTreeModel>(wrap_root));
  wrap_tree->set_expanded(wrap_outer, true);
  wrap_pane->set_viewport_view(wrap_tree);

  wrap_frame->set_visible(true);
  dynamic_cast<TextScreen &>(screen).clear();
  screen.refresh();
  wrap_frame->set_visible(false);
  std::cout.rdbuf(wrap_old_cout);

  auto wrapped = wrap_capture.str();
  CHECK(wrap_tree->get_width() == wrap_pane->get_viewport()->get_width());
  auto long_row = size_t(wrap_tree->get_row_for_node(wrap_long));
  CHECK(wrap_tree->get_row_height(long_row) > wrap_tree->get_row_height());
  CHECK(wrapped.find("alpha") != std::string::npos);
  CHECK(wrapped.find("omega") != std::string::npos);
  CHECK(wrapped.find(glyph(Symbols::VERTICAL_LIGHT)) != std::string::npos);
  CHECK(wrapped.find(glyph(Symbols::T_LEFT_LIGHT)) != std::string::npos or
      wrapped.find(glyph(Symbols::UP_AND_RIGHT_LIGHT)) != std::string::npos);
}
