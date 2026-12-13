#pragma once

#include <tui++/HorizontalAlignment.h>
#include <tui++/event/PropertyChangeEvent.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>
#include <optional>
#include <string>

namespace tui {
class Component;
class SplitPane;
class TitledBorder;
}

namespace tui::laf {

// Paints a SplitPane: the face behind the panes, the divider line and, when
// the feature is on, its one-touch arrows. Each pane's own border paints the
// frame; this delegate installs the default/overridden borders and repaints
// the frame strips when the focus owner moves between the panes.
class SplitPaneUI: public ComponentUI {
  SplitPane *split_pane = nullptr;
  PropertyChangeListener focus_listener;
  bool focus_listening = false;

public:
  virtual ~SplitPaneUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // The pane border from the "SplitPane.Pane" theme block. The split installs
  // one per unframed pane; a caller that needs a title builds the same border
  // here, so the theme keys live in one place. An unset alignment takes the
  // block's "TitleAlignment".
  static std::shared_ptr<TitledBorder> create_pane_border(Component const &scope, std::string title = { },
                                                          std::optional<HorizontalAlignment> alignment = std::nullopt);

  // Draws the one-touch arrows for the pane's current state. The split calls
  // it after the divider when it is rendered, or after the children when it is
  // hidden, so an arrow on a pane border is not painted over.
  void paint_one_touch(Graphics &g, SplitPane const &pane) const;

  // Rebuilds each active pane's border from its override or the theme.
  void install_panes();

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

private:
  void repaint_pane_frames();
};

}
