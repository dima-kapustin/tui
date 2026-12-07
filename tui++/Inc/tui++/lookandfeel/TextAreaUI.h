#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui {
class TextArea;
}

namespace tui::laf {

// The look of a TextArea: the face, the visible rows with the selection,
// search-match and occurrence highlights, the caret and the message row. The
// area keeps the buffer, the caret, the selection, the search and the
// commands; this delegate paints and owns the theme colors.
class TextAreaUI: public ComponentUI {
  TextArea *area = nullptr;

public:
  virtual void install_ui(std::shared_ptr<Component> const &c) override;
  virtual void uninstall_ui(std::shared_ptr<Component> const &c) override;

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
};

}
