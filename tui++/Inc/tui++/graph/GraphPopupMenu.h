#pragma once

// GraphPopupMenu - the context menu of a GraphView:
//
//     Copy
//     Copy Label
//     ------
//     Select Label
//     Select All
//
// Copy copies the selected labels and is live only with a selection; Copy
// Label copies the label under the popup trigger without changing the
// selection; Select Label selects that label; Select All always runs. Copy
// shows Ctrl+C and Select All shows Ctrl+A in the row's right-aligned
// accelerator column. The rows re-ask the view whenever the menu is about to
// show, and GraphView installs the menu on itself when it is created.

#include <tui++/AbstractAction.h>
#include <tui++/PopupMenu.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tui {

namespace laf {
class GraphPopupMenuUI;
}

class GraphView;

namespace detail {

class GraphPopupAction: public AbstractAction {
  std::weak_ptr<GraphView> const target;
  std::function<bool(GraphView const &)> const can_do;
  std::function<void(GraphView &)> const do_it;

public:
  GraphPopupAction(std::string const &name, std::shared_ptr<GraphView> const &target,
                   std::function<bool(GraphView const &)> can_do, std::function<void(GraphView &)> do_it) :
      target(target), can_do(std::move(can_do)), do_it(std::move(do_it)) {
    set_name(name);
  }

  void refresh() {
    if (auto target = this->target.lock()) {
      set_enabled(this->can_do(*target));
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

class GraphPopupMenu: public PopupMenu {
  std::weak_ptr<GraphView> view;
  std::vector<std::shared_ptr<detail::GraphPopupAction>> actions;

protected:
  GraphPopupMenu(std::shared_ptr<GraphView> const &view);

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);

  virtual void init() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  void refresh_actions();

  friend class laf::GraphPopupMenuUI;
};

std::shared_ptr<GraphPopupMenu> create_graph_popup_menu(std::shared_ptr<GraphView> const &view);

}
