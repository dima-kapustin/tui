#include <tui++/lookandfeel/SplitPaneUI.h>

#include <tui++/Border.h>
#include <tui++/Graphics.h>
#include <tui++/Insets.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/SplitPane.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>

#include <tui++/border/LineBorder.h>
#include <tui++/border/TitledBorder.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

namespace {

void draw_arrow(Graphics &g, Rectangle const &bounds, Char const &glyph) {
  auto metrics = screen.get_text_metrics();
  auto width = metrics->get_char_width(glyph.get_code());
  auto height = metrics->get_line_height();
  // The plate is the glyph's cell centered on the arrow bounds: both arrows
  // share the same bounds, so the two plates stack without a horizontal shift.
  auto plate = Rectangle { bounds.x + (bounds.width - width) / 2, bounds.y + (bounds.height - height) / 2, width, height };
  auto background = g.get_background_color();
  g.fill_rect(plate);
  // Center the ink box inside the plate: the left and right triangles carry
  // different bearings in the raster font, so placing the pen at the plate
  // origin leaves them off the same vertical line. The plate's fill must stay
  // where it is, so the glyph is drawn without a background cell.
  auto box = metrics->get_glyph_bounds(glyph.get_code());
  g.set_background_color(std::nullopt);
  g.draw_char(glyph, plate.x + (width - box.width) / 2 - box.x, plate.y + (height - box.height) / 2 - box.y);
  g.set_background_color(background);
}

}

std::shared_ptr<TitledBorder> SplitPaneUI::create_pane_border(Component const &scope, std::string title, std::optional<HorizontalAlignment> alignment) {
  auto line = std::dynamic_pointer_cast<LineBorder>(LookAndFeel::get_border(&scope, "SplitPane.Pane.Border"));
  if (not line) {
    auto color = LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.ForegroundColor");
    if (not color) {
      color = scope.get_foreground_color();
    }
    line = std::make_shared<LineBorder>(Stroke::LIGHT, color);
  }
  if (not alignment) {
    alignment = parse_horizontal_alignment(LookAndFeel::get<std::string>(&scope, "SplitPane.Pane.TitleAlignment", "LEFT"));
  }
  return std::make_shared<TitledBorder>(
      std::move(line),
      LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.FocusedColor"),
      std::move(title),
      LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.TitleForegroundColor"),
      LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.FocusedTitleForegroundColor"),
      LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.TitleBackgroundColor"),
      LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.FocusedTitleBackgroundColor"),
      *alignment);
}

SplitPaneUI::~SplitPaneUI() {
  if (this->focus_listening) {
    KeyboardFocusManager::single->remove_property_change_listener("focusOwner", this->focus_listener);
  }
}

void SplitPaneUI::install_ui(std::shared_ptr<Component> const &c) {
  this->split_pane = static_cast<SplitPane*>(c.get());
  LookAndFeel::install(c.get(), "Opaque", true);
  LookAndFeel::install_colors(c.get(), "SplitPane.BackgroundColor", "SplitPane.ForegroundColor");

  this->focus_listener = [this](PropertyChangeEvent &) {
    this->repaint_pane_frames();
  };
  KeyboardFocusManager::single->add_property_change_listener("focusOwner", this->focus_listener);
  this->focus_listening = true;

  install_panes();
}

void SplitPaneUI::uninstall_ui(std::shared_ptr<Component> const &) {
  if (this->focus_listening) {
    KeyboardFocusManager::single->remove_property_change_listener("focusOwner", this->focus_listener);
    this->focus_listening = false;
  }
  this->split_pane = nullptr;
}

void SplitPaneUI::install_panes() {
  if (not this->split_pane) {
    return;
  }
  auto install = [this](std::shared_ptr<Panel> const &pane, std::optional<std::shared_ptr<Border>> const &override) {
    if (not pane) {
      return;
    }
    auto border = std::shared_ptr<Border> { };
    if (override) {
      border = *override;
    } else {
      border = create_pane_border(*this->split_pane);
    }
    pane->set_border(border);
    pane->revalidate();
    pane->repaint();
  };

  auto horizontal = this->split_pane->orientation == Orientation::HORIZONTAL;
  install(this->split_pane->left_pane, horizontal ? this->split_pane->left_border : this->split_pane->top_border);
  install(this->split_pane->right_pane, horizontal ? this->split_pane->right_border : this->split_pane->bottom_border);
  this->split_pane->invalidate();
}

void SplitPaneUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &pane = static_cast<SplitPane const &>(*c);
  auto background = pane.get_background_color().value_or(Color { 0, 0, 0 });
  auto foreground = pane.get_foreground_color().value_or(Color { WHITE_COLOR });
  g.set_background_color(background);
  g.set_foreground_color(foreground);
  g.fill_rect(0, 0, c->get_width(), c->get_height());

  auto divider = pane.get_divider_bounds();
  auto border = LookAndFeel::get_border(&pane, "SplitPane.Divider");
  auto const *line = dynamic_cast<LineBorder const *>(border.get());
  if (pane.is_divider_rendered() and not divider.empty() and line) {
    g.set_background_color(background);
    g.set_foreground_color(line->get_line_color());
    g.set_stroke(line->get_stroke());
    if (pane.get_orientation() == Orientation::HORIZONTAL) {
      g.draw_vline(divider.x + divider.width / 2, divider.y, divider.height);
    } else {
      g.draw_hline(divider.x, divider.y + divider.height / 2, divider.width);
    }
  }

  if (pane.is_divider_rendered()) {
    paint_one_touch(g, pane);
  }
}

void SplitPaneUI::paint_one_touch(Graphics &g, SplitPane const &pane) const {
  auto touch = pane.get_one_touch();
  if (not touch) {
    return;
  }
  // The split's face carries both a divider arrow and one drawn over a pane
  // border: the face is the plate that makes the small glyph stand out from
  // whatever line color the border has.
  g.set_background_color(pane.get_background_color());
  g.set_foreground_color(pane.get_foreground_color());
  if (pane.get_orientation() == Orientation::HORIZONTAL) {
    // A collapsed side keeps only its restore arrow; otherwise the leading
    // arrow collapses the left component and the trailing one the right.
    if (touch->leading_collapsed) {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK);
    } else if (touch->trailing_collapsed) {
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_LEFT_POINTING_SMALL_BLACK);
    } else {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_LEFT_POINTING_SMALL_BLACK);
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK);
    }
  } else {
    if (touch->leading_collapsed) {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK);
    } else if (touch->trailing_collapsed) {
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_UP_POINTING_SMALL_BLACK);
    } else {
      draw_arrow(g, touch->leading, Symbols::TRIANGLE_UP_POINTING_SMALL_BLACK);
      draw_arrow(g, touch->trailing, Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK);
    }
  }
}

void SplitPaneUI::repaint_pane_frames() {
  if (not this->split_pane) {
    return;
  }
  auto repaint = [this](std::shared_ptr<Panel> const &pane) {
    if (not pane or not pane->is_visible()) {
      return;
    }
    auto bounds = pane->get_bounds();
    if (bounds.width <= 0 or bounds.height <= 0) {
      return;
    }
    auto insets = pane->get_insets();
    if (insets == Insets { }) {
      return;
    }
    auto split = this->split_pane;
    split->repaint(bounds.x, bounds.y, bounds.width, insets.top);
    split->repaint(bounds.x, bounds.y + bounds.height - insets.bottom, bounds.width, insets.bottom);
    auto middle = bounds.height - insets.top - insets.bottom;
    if (middle > 0) {
      split->repaint(bounds.x, bounds.y + insets.top, insets.left, middle);
      split->repaint(bounds.x + bounds.width - insets.right, bounds.y + insets.top, insets.right, middle);
    }
  };
  repaint(this->split_pane->left_pane);
  repaint(this->split_pane->right_pane);
}

}
