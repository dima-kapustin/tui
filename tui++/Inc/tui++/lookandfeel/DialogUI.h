#pragma once

#include <tui++/Component.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

// The dialog's delegate: the dialog chrome the look-and-feel gives it -- an
// opaque face on the system control colors and the drop shadow the theme
// defines for dialogs (Window installs "Dialog.Shadow"). The border
// belongs to the root pane, which owns the window decorations (Dialog::init
// installs it) and insets the content with it.
class DialogUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override {
    ComponentUI::install_ui(c);

    // A theme nests the dialog's overrides under Dialog { ... }: the scope lets
    // a Dialog block replace the window's keys for this dialog alone (a
    // Dialog.FlashColor over Window.FlashColor) while the dialog's own keys
    // stay reachable after the scope prefix.
    c->set_client_property(LookAndFeel::SCOPE_PROPERTY, std::string("Dialog"));

    // A window is opaque when it has a background color (Window::is_opaque);
    // installing one gives the dialog a face of its own instead of letting
    // the windows below show through it, which is what makes the shadow and
    // the dialog's own rectangle read as one surface.
    LookAndFeel::install_colors(c.get(), "Dialog.BackgroundColor", "Dialog.ForegroundColor");
    LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "Dialog.CornerRadius", 0));
  }
};

}
