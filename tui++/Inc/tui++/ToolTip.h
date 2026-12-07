#pragma once

#include <tui++/Component.h>

namespace tui {
namespace laf {
class ToolTipUI;
}

// ToolTip - the text a tooltip window shows for a hovered component. The
// ToolTipManager creates one per hover, so the text it paints is the text the
// hovered component had when the pointer stopped.
class ToolTip: public Component {
  using base = Component;

  Property<std::string> tip_text { this, "TipText" };

public:
  std::string const& get_tip_text() const {
    return this->tip_text;
  }

  void set_tip_text(std::string const &text);

  std::shared_ptr<laf::ToolTipUI> get_ui() const;

protected:
  ToolTip() = default;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  virtual void init() override {
    base::init();
    set_focusable(false);
  }

  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;
};

}
