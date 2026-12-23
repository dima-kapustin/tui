#include <tui++/lookandfeel/ColorChooserUI.h>

#include <tui++/ColorChooser.h>
#include <tui++/ComboBox.h>
#include <tui++/Slider.h>
#include <tui++/TextField.h>

#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

void ColorChooserUI::install_ui(std::shared_ptr<Component> const &c) {
  this->chooser = static_cast<ColorChooser *>(c.get());
  ComponentUI::install_ui(c);
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "ColorChooser.BackgroundColor", "ColorChooser.ForegroundColor");
  LookAndFeel::install_border(c.get(), "ColorChooser.Border");
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "ColorChooser.CornerRadius", 0));

  auto weak_component = std::weak_ptr<Component> { c };
  this->palette_listener = forward_to_ui<ColorChooserUI>(weak_component, &ColorChooserUI::palette_changed);
  this->plane_listener = forward_to_ui<ColorChooserUI>(weak_component, &ColorChooserUI::plane_changed);
  this->fields_listener = forward_to_ui<ColorChooserUI>(weak_component, &ColorChooserUI::fields_changed);
  this->sliders_listener = forward_to_ui<ColorChooserUI>(weak_component, &ColorChooserUI::sliders_changed);
  this->hex_change_listener = forward_to_ui<ColorChooserUI>(weak_component, &ColorChooserUI::hex_changed);
  this->hex_action_listener = forward_to_ui<ColorChooserUI>(weak_component, &ColorChooserUI::hex_action);
  this->hex_focus_listener = forward_to_ui<ColorChooserUI>(weak_component, &ColorChooserUI::hex_focus_changed);

  this->chooser->palette_combo->add_listener(this->palette_listener);
  if (auto plane = this->chooser->get_plane()) {
    plane->add_listener(this->plane_listener);
  }
  for (auto const &field : { this->chooser->red_field, this->chooser->green_field, this->chooser->blue_field }) {
    field->add_listener(this->fields_listener);
  }
  for (auto const &slider : { this->chooser->red_slider, this->chooser->green_slider, this->chooser->blue_slider }) {
    slider->get_model()->add_listener(this->sliders_listener);
  }
  this->chooser->hex_field->add_listener(this->hex_change_listener);
  this->chooser->hex_field->add_listener(this->hex_action_listener);
  this->chooser->hex_field->add_listener(this->hex_focus_listener);
}

void ColorChooserUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  if (this->chooser) {
    this->chooser->hex_field->remove_listener(this->hex_focus_listener);
    this->chooser->hex_field->remove_listener(this->hex_action_listener);
    this->chooser->hex_field->remove_listener(this->hex_change_listener);
    for (auto const &slider : { this->chooser->red_slider, this->chooser->green_slider, this->chooser->blue_slider }) {
      slider->get_model()->remove_listener(this->sliders_listener);
    }
    for (auto const &field : { this->chooser->red_field, this->chooser->green_field, this->chooser->blue_field }) {
      field->remove_listener(this->fields_listener);
    }
    if (auto plane = this->chooser->get_plane()) {
      plane->remove_listener(this->plane_listener);
    }
    this->chooser->palette_combo->remove_listener(this->palette_listener);
  }
  this->chooser = nullptr;
  ComponentUI::uninstall_ui(c);
}

void ColorChooserUI::palette_changed(ActionEvent &) {
  this->chooser->on_palette_changed();
}

void ColorChooserUI::plane_changed(ChangeEvent &) {
  this->chooser->on_plane_changed();
}

void ColorChooserUI::fields_changed(ChangeEvent &) {
  this->chooser->on_fields_changed();
}

void ColorChooserUI::sliders_changed(ChangeEvent &) {
  this->chooser->on_sliders_changed();
}

void ColorChooserUI::hex_changed(ChangeEvent &) {
  this->chooser->on_hex_changed();
}

void ColorChooserUI::hex_action(ActionEvent &) {
  this->chooser->update_preview();
}

void ColorChooserUI::hex_focus_changed(FocusEvent &e) {
  if (e.id == FocusEvent::FOCUS_LOST) {
    this->chooser->update_preview();
  }
}

}
