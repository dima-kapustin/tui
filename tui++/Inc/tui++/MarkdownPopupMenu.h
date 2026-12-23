#pragma once

// MarkdownPopupMenu - the context menu of a MarkdownView:
//
//     Copy
//     Copy Block
//     ------
//     Select Block
//     Collapse / Expand
//     Select All
//
// Copy is always shown and live only with a selection; Copy Block copies the
// top-level block under the popup trigger without changing the selection, so
// a chat turn's `::: owner` block copies as one message; Select Block selects
// that block; the Collapse/Expand row targets the `<details>` block at or
// enclosing the trigger and swaps its label with the block's state; Select All
// always runs. Copy shows Ctrl+C and Select All shows Ctrl+A in the row's
// right-aligned accelerator column, like a menu-bar dropdown. An application
// appends its own rows with add_action (after create_markdown_popup_menu and
// before installing the menu with set_component_popup_menu); they join the
// built-in rows in append order. Every row re-asks the view whenever the menu
// is about to show, and the view installs the default menu on itself when it
// is created (see MarkdownView::init).

#include <tui++/AbstractAction.h>
#include <tui++/PopupMenu.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tui {

namespace laf {
class MarkdownPopupMenuUI;
}

class MarkdownView;

namespace detail {

// One row's action over the view; the enablement and optional dynamic label
// are re-asked when the menu is about to show.
class MarkdownPopupAction: public AbstractAction {
  std::weak_ptr<MarkdownView> const target;
  std::function<bool(MarkdownView const &)> const can_do;
  std::function<void(MarkdownView &)> const do_it;
  std::function<std::string(MarkdownView const &)> const label;

public:
  MarkdownPopupAction(std::string const &name, std::shared_ptr<MarkdownView> const &target, std::function<bool(MarkdownView const &)> can_do, std::function<void(MarkdownView &)> do_it, std::function<std::string(MarkdownView const &)> label = { }) :
      target(target), can_do(std::move(can_do)), do_it(std::move(do_it)), label(std::move(label)) {
    set_name(name);
  }

  void refresh() {
    if (auto target = this->target.lock()) {
      set_enabled(this->can_do(*target));
      if (this->label) {
        set_name(this->label(*target));
      }
    } else {
      set_enabled(false);
    }
  }

  virtual void action_performed(ActionEvent &) override {
    if (auto target = this->target.lock()) {
      this->do_it(*target);
    }
  }
};

}

class MarkdownPopupMenu: public PopupMenu {
  std::weak_ptr<MarkdownView> view;
  std::vector<std::shared_ptr<detail::MarkdownPopupAction>> actions;

public:
  // Appends one row whose enablement and optional dynamic label are re-asked
  // from the view whenever the menu becomes visible, alongside the built-in
  // rows; activating it runs `do_it` on the view.
  std::shared_ptr<MenuItem> add_action(std::string const &name,
      std::function<bool(MarkdownView const &)> can_do,
      std::function<void(MarkdownView &)> do_it,
      std::function<std::string(MarkdownView const &)> label = { });

protected:
  MarkdownPopupMenu(std::shared_ptr<MarkdownView> const &view);

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);

  virtual void init() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  // Asks the view what it can do right now and publishes the answers to the
  // rows' actions.
  void refresh_actions();

  friend class laf::MarkdownPopupMenuUI;
};

std::shared_ptr<MarkdownPopupMenu> create_markdown_popup_menu(std::shared_ptr<MarkdownView> const &view);

}
