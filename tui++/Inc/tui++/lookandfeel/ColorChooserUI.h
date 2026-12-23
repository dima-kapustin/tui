#pragma once

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/lookandfeel/PanelUI.h>

#include <functional>
#include <memory>

namespace tui {
class ColorChooser;
}

namespace tui::laf {

// The color chooser pane's face and frame: the pane is opaque so it covers
// the editor under its popup, and the light border is its own box inside a
// dialog or around the popup. It also installs the listeners on the fields,
// the sliders, the palette combo and the true-color plane that keep the
// chooser's color, controls and preview in step; the chooser keeps the color,
// the controls, the palettes and the update guard.
class ColorChooserUI: public PanelUI {
  ColorChooser *chooser = nullptr;
  ActionListener palette_listener;
  ChangeListener plane_listener;
  ChangeListener fields_listener;
  ChangeListener sliders_listener;
  ChangeListener hex_change_listener;
  ActionListener hex_action_listener;
  std::function<void(FocusEvent &)> hex_focus_listener;

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

private:
  void palette_changed(ActionEvent &e);
  void plane_changed(ChangeEvent &e);
  void fields_changed(ChangeEvent &e);
  void sliders_changed(ChangeEvent &e);
  void hex_changed(ChangeEvent &e);
  void hex_action(ActionEvent &e);
  void hex_focus_changed(FocusEvent &e);
};

}
