#include <tui++/lookandfeel/ButtonUI.h>

#include <tui++/lookandfeel/LazyActionMap.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/Translations.h>
#include <tui++/lookandfeel/basic/ToggleIndicator.h>

#include <tui++/ActionMap.h>
#include <tui++/InputMap.h>
#include <tui++/KeyStroke.h>
#include <tui++/event/KeyEvent.h>

#include <tui++/AbstractButton.h>
#include <tui++/Button.h>
#include <tui++/Switch.h>
#include <tui++/ToggleButton.h>
#include <tui++/CheckBox.h>
#include <tui++/RadioButton.h>
#include <tui++/Char.h>
#include <tui++/CharIterator.h>
#include <tui++/Color.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/Icon.h>
#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/Shadow.h>
#include <tui++/TextMetrics.h>

#include <cassert>
#include <chrono>
#include <optional>
#include <utility>

namespace tui::laf {

// The theme keys of the button family's keyboard resources. The four button
// kinds take the same gestures, so one pair of maps serves them all.
constexpr std::string_view ACTION_MAP_KEY = "Button.ActionMap";
constexpr std::string_view FOCUS_INPUT_MAP_KEY = "Button.FocusInputMap";

// The command of the keyboard click, the way the menu items name theirs.
constexpr std::string CLICK = "do_click";

namespace {

// The kind of indicator the button draws in front of its label, or NONE for
// plain buttons and toggles.
IndicatorKind indicator_kind(Component const *c) {
  if (is_a<CheckBox>(c)) {
    return IndicatorKind::CHECKBOX;
  } else if (is_a<RadioButton>(c)) {
    return IndicatorKind::RADIO;
  }
  return IndicatorKind::NONE;
}

// The theme property prefix of the button kind: "Button", "ToggleButton",
// "CheckBox", "RadioButton" or "Switch".
std::string property_prefix(Component const *c) {
  if (is_a<CheckBox>(c)) {
    return "CheckBox";
  } else if (is_a<RadioButton>(c)) {
    return "RadioButton";
  } else if (is_a<Switch>(c)) {
    return "Switch";
  } else if (is_a<ToggleButton>(c)) {
    return "ToggleButton";
  }
  return "Button";
}

// Whether the button is an active toggle of a face-carrying kind: selected,
// with no indicator to show the state for it. Its face is the state: it fills
// the whole button -- margins and bracket cells included -- with the pressed
// color, the way a focused button fills it with the highlight colors. The
// switch shows its state in its track and opts out of the face (see SwitchUI).
bool is_active_toggle(AbstractButton const *button) {
  return indicator_kind(button) == IndicatorKind::NONE and is_a<ToggleButton>(button) and not is_a<Switch>(button) and button->get_model()->is_selected();
}

// Whether the button's model is in a pressed or selected state that the
// delegate paints as "down": a button while it is held down, and a selected
// toggle button (which the highlight colors paint when the theme defines them,
// the dark face otherwise). A selected check/radio carries its state in the
// indicator glyph: a face painted under it would be a box around the glyph in
// the cell grid, not around the ink the terminal draws.
bool paints_pressed(AbstractButton const *button) {
  auto const &model = button->get_model();
  if (model->is_pressed() and model->is_armed()) {
    return true;
  }
  return is_active_toggle(button);
}

// Whether the button is in the click's momentary "down" state -- pressed
// while the pointer is still on it. An active toggle keeps its highlight look
// after the click, but it does not move.
bool momentarily_pressed(AbstractButton const *button) {
  auto const &model = button->get_model();
  return button->is_enabled() and model->is_pressed() and model->is_armed();
}

// The color the "down" state fills the face with: the background, shaded one
// step short of Color::darker(), so the pressed face stays a light gray the
// text reads on. Falls back to the system control color when the button has no
// background.
Color pressed_color(AbstractButton const *button) {
  auto background = button->get_background_color().value_or(Color { 0xC0, 0xC0, 0xC0 });
  return { background.red() * 5 / 6, background.green() * 5 / 6, background.blue() * 5 / 6 };
}

// Fills the face with the theme's corners: the rounded primitive draws the
// same radius as a rounded LineBorder (half the font size on the pixel
// screen), and a zero radius keeps square corners.
void fill_button_face(Graphics &g, Component const &c, Rectangle const &face) {
  if (face.empty()) {
    return;
  }
  if (c.get_corner_radius() > 0) {
    g.fill_rounded_rect(face);
  } else {
    g.fill_rect(face);
  }
}

// The color of the button's label: the theme's
// "<Prefix>.DisabledForegroundColor" while the button is disabled, else the
// button's own foreground when one is installed, else the system control text
// color (the theme's "<Prefix>.ForegroundColor" defaults are installed onto
// the button by install_ui, so this fallback only fires before that or
// without a theme).
Color text_color(AbstractButton const *button) {
  if (not button->is_enabled()) {
    if (auto disabled = LookAndFeel::get<std::optional<Color>>(button, property_prefix(button) + ".DisabledForegroundColor")) {
      return *disabled;
    }
  }
  return button->get_foreground_color().value_or(Color { 0, 0, 0 });
}

// The foreground and background of a focused button's face and label, or
// nothing when the kind defines none in the theme (the sixel theme clears
// them), the button does not paint its focus, or the click's momentary "down"
// face is the state to show. A selected toggle is not a focus: it fills its
// face with the pressed color instead (see is_active_toggle). A shadowed
// button keeps the focus face while the click holds it down: the face moves
// into the shadow's room, so the focus has to show at both the up and the down
// position. A button whose colors the program set keeps them: its focus face is
// the same pair swapped, so the custom foreground and background both stay
// visible while it holds the focus.
std::optional<std::pair<Color, Color>> focus_colors(AbstractButton const *button) {
  if (not button->is_enabled() or not button->is_focus_owner() or not button->is_focus_painted()) {
    return {};
  }
  if (momentarily_pressed(button) and not button->get_shadow()) {
    return {};
  }

  auto const &prefix = property_prefix(button);
  auto background = LookAndFeel::get<std::optional<Color>>(button, prefix + ".FocusBackgroundColor");
  auto foreground = LookAndFeel::get<std::optional<Color>>(button, prefix + ".FocusForegroundColor");
  if (not background or not foreground) {
    return {};
  }

  auto const &own_background = button->get_background_color();
  auto const &own_foreground = button->get_foreground_color();
  if (own_background and own_foreground and (not is_theme_resource(own_background.value()) or not is_theme_resource(own_foreground.value()))) {
    return std::pair { *own_background, *own_foreground };
  }
  return std::pair { *foreground, *background };
}

// Draws `text` starting at (x, y), clipping at the content area's right edge
// `limit`. `focus_underline` underlines the drawn glyphs (the keyboard focus
// marker of a button whose focus is painted). The mnemonic letter is
// overlaid bold+underlined, the way menu items show theirs.
void paint_clipped_text(Graphics &g, TextMetrics const *metrics, std::string_view text, int x, int y, int limit, AbstractButton const *button, bool focus_underline) {
  if (text.empty()) {
    return;
  }

  // The mnemonic underline: the index the button tracks, while the label drawn
  // is the program's own text; a translated label is searched for the letter
  // instead (a translation may move it, or drop it altogether).
  auto mnemonic_index = -1;
  if (button->get_mnemonic().get_code() != 0) {
    if (text == button->get_text()) {
      mnemonic_index = button->get_displayed_mnemonic_index();
    } else if (auto pos = text.find(button->get_mnemonic()); pos != text.npos) {
      mnemonic_index = int(pos);
    }
  }

  auto pos = std::string::size_type { 0 };
  auto cell = x;
  for (auto it = to_chars(text), last = end(it); it != last; ++it) {
    auto glyph = *it;
    auto width = metrics->get_char_width(glyph.get_code());
    if (cell + width > limit) {
      break;
    }
    auto is_mnemonic = mnemonic_index >= 0 and pos == std::string::size_type(mnemonic_index);
    auto attributes = is_mnemonic ? std::optional<Attributes> { Attribute::BOLD | Attribute::UNDERLINE } : (focus_underline ? std::optional<Attributes> { Attribute::UNDERLINE } : std::nullopt);
    g.draw_char(glyph, cell, y, attributes);
    cell += width;
    pos += glyph.byte_length();
  }
}

}

void ButtonUI::install_ui(std::shared_ptr<Component> const &c) {
  this->button = static_cast<AbstractButton*>(c.get());
  auto const &prefix = property_prefix(c.get());

  // The button family is opaque and filled, on the theme's
  // "<Prefix>.BackgroundColor"/"<Prefix>.ForegroundColor" and outlined by the theme's
  // "<Prefix>.Border" (the chrome that reflects the model's pressed state).
  // CheckBox/RadioButton turn their borders off in their constructors and
  // paint only the indicator, so the theme's border keys of those kinds are
  // intentionally left undefined.
  LookAndFeel::install(c.get(), "Opaque", LookAndFeel::get<bool>(prefix + ".Opaque", true));
  LookAndFeel::install(c.get(), "Margin", LookAndFeel::get<std::optional<Insets>>(prefix + ".Margin"));
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), prefix + ".CornerRadius", 0));
  // The gap between the icon and the label is in screen units: the text theme
  // has no key for it, and the pixel theme widens it to half a cell.
  LookAndFeel::install(c.get(), "IconTextGap", LookAndFeel::get<unsigned>(prefix + ".IconTextGap", this->button->get_icon_text_gap()));
  LookAndFeel::install_colors(c.get(), prefix + ".BackgroundColor", prefix + ".ForegroundColor");
  LookAndFeel::install_border(c.get(), prefix + ".Border");

  // The shadow the button may cast: the theme's "<Prefix>.Shadow" unless the
  // program set one (see AbstractButton::get_shadow). The button's border
  // reserves its room, so a shadow widens the button's box.
  LookAndFeel::install(c.get(), "Shadow", LookAndFeel::get<std::optional<Shadow>>(prefix + ".Shadow"));

  install_listeners();
  install_keyboard_actions();
}

void ButtonUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  uninstall_keyboard_actions();
  uninstall_listeners();
  this->button = nullptr;
}

void ButtonUI::update(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const *button = static_cast<AbstractButton const*>(c.get());
  auto shadow = button->get_shadow();
  auto insets = shadow ? shadow->get_insets() : Insets { };
  auto face = Rectangle { insets.left, insets.top, c->get_width() - insets.width(), c->get_height() - insets.height() };
  // A pressed button presses its face into the shadow's room (see
  // ButtonBorder); the fill follows it, and the vacated cells keep the
  // background behind the button.
  if (shadow and momentarily_pressed(button)) {
    face.x += shadow->offset.x;
    face.y += shadow->offset.y;
  }
  c->paint_background(g, face);
  paint(g, c);
}

void ButtonUI::install_listeners() {
  auto weak_component = this->button->weak_from_this();
  this->mouse_pressed_listener = forward_to_ui<ButtonUI>(weak_component, &ButtonUI::mouse_pressed);
  this->mouse_released_listener = forward_to_ui<ButtonUI>(weak_component, &ButtonUI::mouse_released);
  this->mouse_overed_listener = forward_to_ui<ButtonUI>(weak_component, &ButtonUI::mouse_overed);
  this->focus_listener = forward_to_ui<ButtonUI>(weak_component, &ButtonUI::focus_changed);
  this->button->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->button->add_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
  this->button->add_listener(this->mouse_overed_listener);
  this->button->add_listener(this->focus_listener);
}

void ButtonUI::uninstall_listeners() {
  this->button->remove_listener(this->focus_listener);
  this->button->remove_listener(this->mouse_overed_listener);
  this->button->remove_listener(MousePressEvent::MOUSE_RELEASED, this->mouse_released_listener);
  this->button->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
}

void ButtonUI::install_keyboard_actions() {
  install_lazy_action_map();
  install_focus_input_map();
}

void ButtonUI::uninstall_keyboard_actions() {
  // The maps are theme resources parented by the button's own (empty) maps:
  // both go away with the button, and the theme keeps the shared resources
  // for the next one.
}

void ButtonUI::install_lazy_action_map() {
  auto action_map = LookAndFeel::get<std::shared_ptr<ActionMap>>(ACTION_MAP_KEY);
  if (not action_map) {
    action_map = LookAndFeel::make_theme_resource<LazyActionMap>(load_action_map);
    LookAndFeel::put(ACTION_MAP_KEY, action_map);
  }
  LookAndFeel::replace_action_map(this->button, action_map);
}

void ButtonUI::load_action_map(LazyActionMap &map) {
  // Space clicks the focused button. A terminal reports no key release, so
  // the one stroke does the whole click -- what a mouse release over the
  // button does -- and the model fires its action exactly once.
  map.emplace(CLICK, [](ActionEvent &e) {
    std::static_pointer_cast<AbstractButton>(e.source)->do_click(std::chrono::milliseconds::zero());
  });
}

void ButtonUI::install_focus_input_map() {
  auto input_map = LookAndFeel::get<std::shared_ptr<InputMap>>(FOCUS_INPUT_MAP_KEY);
  if (not input_map) {
    input_map = LookAndFeel::make_theme_resource<InputMap>();
    input_map->emplace(KeyStroke(KeyEvent::VK_SPACE, InputEvent::NO_MODIFIERS), CLICK);
    LookAndFeel::put(FOCUS_INPUT_MAP_KEY, input_map);
  }
  LookAndFeel::replace_input_map(this->button, Component::WHEN_FOCUSED, input_map);
}

void ButtonUI::mouse_pressed(MousePressEvent &e) {
  if (e.id != MousePressEvent::MOUSE_PRESSED or e.button != MouseEvent::LEFT_BUTTON or not this->button->is_enabled()) {
    return;
  }

  // The press takes the focus (a mouse event, so a radio button's group does
  // not redirect it to its selected member the way traversal does) and puts
  // the model into the armed+pressed state the delegate paints as "down".
  this->button->request_focus(FocusEvent::Cause::MOUSE_EVENT);

  auto const &model = this->button->get_model();
  model->set_armed(true);
  model->set_pressed(true);
}

void ButtonUI::mouse_released(MousePressEvent &e) {
  if (e.id != MousePressEvent::MOUSE_RELEASED or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }

  // Dropping the pressed state fires the model's action while the button is
  // still armed (the pointer is on it); the disarm that follows leaves a
  // release outside the button without an action.
  auto const &model = this->button->get_model();
  model->set_pressed(false);
  model->set_armed(false);
}

void ButtonUI::mouse_overed(MouseOverEvent &e) {
  auto const &model = this->button->get_model();
  if (not model->is_pressed() or not this->button->is_enabled()) {
    return;
  }

  // While the button is held, leaving it disarms and coming back arms again:
  // the "down" look follows the pointer, and only a release over the button
  // fires its action.
  model->set_armed(e.type() == MouseOverEvent::MOUSE_ENTERED);
}

void ButtonUI::focus_changed(FocusEvent &e) {
  // Remember whether the focus came from a click (see is_focus_from_mouse),
  // and repaint as the underline comes and goes: focus events do not repaint
  // by themselves.
  if (e.id == FocusEvent::FOCUS_GAINED) {
    this->button->focus_from_mouse = e.cause == FocusEvent::Cause::MOUSE_EVENT;
  }
  this->button->repaint();
}

std::optional<Dimension> ButtonUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto const *button = static_cast<const AbstractButton*>(c.get());
  auto metrics = screen.get_text_metrics();
  auto margin = button->get_margin().value_or(Insets { 0, 0, 0, 0 });

  auto width = content_width(*metrics, *c);

  auto insets = c->get_insets();
  auto height = metrics->get_line_height();
  return Dimension { insets.left + margin.left + width + margin.right + insets.right,
                     insets.top + margin.top + height + margin.bottom + insets.bottom };
}

bool ButtonUI::paints_pressed_face(AbstractButton const *button) const {
  return paints_pressed(button) and button->get_model()->is_enabled();
}

void ButtonUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const *button = static_cast<const AbstractButton*>(c.get());
  auto area = get_content_area(c);
  if (area.empty()) {
    return;
  }

  // The "down" state of a pressed button and of an active toggle fills the
  // face -- the component inside its border insets, margins included -- with
  // the pressed (light gray) color (the border is painted separately and its
  // bracket cells take the same fill). A focused button's face takes the
  // theme's focus colors instead: the same rectangle, between the bracket
  // columns and clear of the shadow bands, which is the face the label and the
  // outline share. A held shadowed button moves its face into the shadow's
  // room (see update); the fill goes with it, so the vacated cells keep the
  // background.
  auto insets = c->get_insets();
  auto face = Rectangle { insets.left, insets.top, c->get_width() - insets.width(), c->get_height() - insets.height() };
  if (auto shadow = button->get_shadow(); shadow and momentarily_pressed(button)) {
    face.x += shadow->offset.x;
    face.y += shadow->offset.y;
  }
  if (auto focus = focus_colors(button)) {
    auto [foreground, background] = *focus;
    g.set_foreground_color(foreground);
    g.set_background_color(background);
    fill_button_face(g, *c, face);

  } else if (paints_pressed_face(button)) {
    g.set_background_color(pressed_color(button));
    fill_button_face(g, *c, face);
  }

  paint_content(g, c);
}

void ButtonUI::paint_content(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto area = get_content_area(c);
  if (area.empty()) {
    return;
  }

  auto const *button = static_cast<const AbstractButton*>(c.get());
  auto metrics = screen.get_text_metrics();

  // The label and the leading visual take the focused face's colors when the
  // theme gives them, and the pressed face's background otherwise (the face
  // fill needs the label drawn on it); the border reads the same colors off
  // the graphics for its outline.
  auto focus = focus_colors(button);
  auto foreground = focus ? focus->first : text_color(button);
  auto background = focus ? focus->second : (paints_pressed_face(button) ? pressed_color(button) : c->get_background_color());
  g.set_foreground_color(foreground);
  g.set_background_color(background);

  // Vertically center the single label line in the content area.
  auto y = area.y + std::max(0, (area.height - metrics->get_line_height()) / 2);

  // Lay the leading visual, the icon and the label out on one line, measuring
  // the line exactly as the preferred size did.
  auto text = displayed_text(*button, button->get_text());
  auto icon_gap = int(button->get_icon_text_gap());
  auto content = content_width(*metrics, *c);

  // Horizontal alignment within the content area.
  auto x = area.x;
  switch (button->get_horizontal_alignment()) {
  case HorizontalAlignment::CENTER:
    x = area.x + std::max(0, (area.width - content) / 2);
    break;
  case HorizontalAlignment::RIGHT:
  case HorizontalAlignment::TRAILING:
    x = area.x + std::max(0, area.width - content);
    break;
  case HorizontalAlignment::LEFT:
  case HorizontalAlignment::LEADING:
    break;
  }

  // The leading visual comes first (the indicator, the switch track) and the
  // label follows the space it used. The icon and the label take the button's
  // own colors back: a leading visual may paint in a palette of its own (the
  // switch's track and thumb are not the button's colors), and the label must
  // not come out in the track's color or on the track's background.
  auto cursor = x + paint_leading(g, *metrics, *c, x, y);
  g.set_foreground_color(foreground);
  g.set_background_color(background);

  auto const &icon = button->get_icon();
  if (icon) {
    icon->paint_icon(c.get(), g, cursor, y);
    cursor += icon->get_icon_width();
  }
  if (not text.empty()) {
    if (icon) {
      cursor += icon_gap;
    }
    // The focus underline is a keyboard focus indicator: a button focused by
    // an activating mouse event must not paint it, because the focus is shown
    // only for keyboard focus. A selected toggle already looks "on", so it
    // keeps no underline either.
    auto focus_underline = button->is_focus_owner() and button->is_focus_painted() and not button->is_focus_from_mouse() and not button->get_model()->is_selected();
    paint_clipped_text(g, metrics.get(), text, cursor, y, area.right(), button, focus_underline);
  }
}

int ButtonUI::content_width(TextMetrics const &metrics, Component const &c) const {
  auto const &button = static_cast<AbstractButton const &>(c);

  // The leading visual (the indicator, the switch track) already ends with its
  // own gap; the button's icon-text gap separates the icon and the label when
  // both are present.
  auto width = leading_width(metrics, c);
  auto const &icon = button.get_icon();
  if (icon) {
    width += icon->get_icon_width();
  }
  if (auto text = displayed_text(button, button.get_text()); not text.empty()) {
    if (icon) {
      width += int(button.get_icon_text_gap());
    }
    width += metrics.get_width(text);
  }
  return width;
}

int ButtonUI::leading_width(TextMetrics const &metrics, Component const &c) const {
  auto kind = indicator_kind(&c);
  return kind == IndicatorKind::NONE ? 0 : indicator_column_width(metrics);
}

int ButtonUI::paint_leading(Graphics &g, TextMetrics const &metrics, Component const &c, int x, int y) const {
  auto kind = indicator_kind(&c);
  if (kind == IndicatorKind::NONE) {
    return 0;
  }

  // A pressed toggle's face fill (see paint) covers the whole content area:
  // the glyph's own cell takes the pressed color here, and the gap to the
  // label keeps the face's cells, so the highlight spans the glyph and the
  // gap the character grid gives it. A selected check/radio has no face fill
  // and both cells keep the content's background.
  //
  // A focused face needs no pressed color: its colors already are the
  // content's.
  auto column = indicator_column_width(metrics);
  auto const &button = static_cast<AbstractButton const &>(c);
  if (not focus_colors(&button) and paints_pressed(&button) and button.is_enabled()) {
    g.set_background_color(pressed_color(&button));
  }
  paint_indicator(g, metrics, kind, x, y, button.get_model()->is_selected());
  return column;
}

Rectangle ButtonUI::get_content_area(std::shared_ptr<const Component> const &c) const {
  auto const *button = static_cast<const AbstractButton*>(c.get());
  auto insets = c->get_insets();
  auto margin = button->get_margin().value_or(Insets { 0, 0, 0, 0 });
  auto x0 = insets.left + margin.left;
  auto y0 = insets.top + margin.top;
  auto x1 = c->get_width() - insets.right - margin.right;
  auto y1 = c->get_height() - insets.bottom - margin.bottom;
  // The content travels with a face pressed into the shadow's room (see
  // ButtonBorder).
  if (auto shadow = button->get_shadow(); shadow and momentarily_pressed(button)) {
    x0 += shadow->offset.x;
    y0 += shadow->offset.y;
    x1 += shadow->offset.x;
    y1 += shadow->offset.y;
  }
  if (x1 <= x0 or y1 <= y0) {
    return { };
  }
  return { x0, y0, x1 - x0, y1 - y0 };
}

}
