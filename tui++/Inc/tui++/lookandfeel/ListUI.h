#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui::laf {

// The look of a List: the face, the selection band, and the visible rows
// handed to the cell renderer. The list keeps the model, the selection and
// the mouse gestures; this delegate paints and owns the theme colors.
class ListUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
