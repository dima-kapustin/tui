#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui::laf {

// The look of a TextField: the themed face, the text with its selection
// highlight, the placeholder hint and the caret. The field keeps its content,
// caret, selection and commands; this delegate paints and owns the theme
// colors.
class TextFieldUI: public ComponentUI {
public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
