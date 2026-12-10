#pragma once

// The look-and-feel delegate for MarkdownView: it paints the measured lines,
// links, quote bars, role/callout boxes, images and the text selection,
// applies the MarkdownView theme, and owns the autoscroll policy. The view
// fires a ChangeEvent when the viewport, the document or the selection
// changes; install_ui registers the listener.

#include <tui++/event/ChangeEvent.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <memory>

namespace tui {
class Graphics;
class MarkdownView;
}

namespace tui::laf {

class MarkdownViewUI: public ComponentUI {
public:
  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;

  // Applies the autoscroll policy to one state change. A look-and-feel that
  // wants a different policy overrides this; follow_tail() and
  // stop_following() change the view's active state.
  virtual void state_changed(ChangeEvent &e);
  void follow_tail();
  void stop_following();

  MarkdownView *view = nullptr;

private:
  // Stored so uninstall_ui removes this exact listener by address.
  ChangeListener change_listener;
  // The position seen on the previous state change; the first event after
  // install only records it, so a fresh delegate does not read a programmatic
  // clamp as the user scrolling up.
  int last_position = 0;
  bool has_last_position = false;
  bool auto_scroll_was_on = false;
};

}
