#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

namespace tui::laf {

// The look of a StatusBar: its face and the three text slots. The slots are
// laid out end-first (the end slot keeps the right edge), then the start slot,
// and the center takes the space between them, so a narrow bar drops the
// center first.
class StatusBarUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
