#pragma once

// EmbedView - the child view of one embed block: a caption row (optional
// title and the maximize/restore glyph) above a ScrollPane holding the nested
// MarkdownView. The hosting MarkdownView owns the maximized state and the
// viewport bounds, so the view asks it to toggle and paints the glyph it
// reports.

#include <tui++/Component.h>
#include <tui++/Rectangle.h>
#include <tui++/markdown/EmbedPlugin.h>

#include <memory>
#include <string>

namespace tui {

class BusyIndicator;
class MarkdownView;
class ScrollPane;

// The document text and its loaded state, shared by the block's BlockContent
// while the block stays in the document: the child view is destroyed when the
// block leaves the render window and recreated from this state on re-entry.
struct EmbedState {
  bool loaded = false;
  std::string text;
};

class EmbedView final: public Component {
  using base = Component;

public:
  std::string to_string() const override;

protected:
  void init() override;
  void do_layout() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

  // The caption glyph is the embed's own control: a cell whose centre lands
  // on it targets the embed, not the deeper content view the cell also
  // overlaps at its pixel edge.
  MouseHit find_mouse_event_target(Rectangle const &cell) const override;

private:
  EmbedView(markdown::Block const *block, std::string title, std::string source, std::string body, std::shared_ptr<EmbedState> state, markdown::EmbedOptions options);

  void start();
  void show_content();
  void toggle_maximized();
  std::shared_ptr<MarkdownView> find_host() const;
  bool is_maximized() const;
  std::string current_glyph() const;
  Rectangle caption_rect() const;
  Rectangle content_rect() const;
  Rectangle glyph_rect() const;

  markdown::Block const *block = nullptr;
  std::string title;
  std::string source;
  std::string body;
  std::shared_ptr<EmbedState> state;
  markdown::EmbedOptions options;
  std::shared_ptr<ScrollPane> pane;
  std::shared_ptr<MarkdownView> document;
  std::shared_ptr<BusyIndicator> busy;

  friend class EmbedViewUI;

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);
};

}
