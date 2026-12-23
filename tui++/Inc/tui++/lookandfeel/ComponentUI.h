#pragma once

#include <tui++/Point.h>
#include <tui++/Dimension.h>

#include <memory>
#include <functional>
#include <optional>

namespace tui {
class Graphics;
class Component;
}

namespace tui::laf {

class ComponentUI {
public:
  virtual ~ComponentUI();

public:
  virtual void install_ui(std::shared_ptr<Component> const &c);
  virtual void uninstall_ui(std::shared_ptr<Component> const &c);

  virtual void update(Graphics &g, std::shared_ptr<const Component> const &c) const;

  virtual std::optional<Dimension> get_preferred_size(std::shared_ptr<const Component> const &c) const;
  virtual std::optional<Dimension> get_minimum_size(std::shared_ptr<const Component> const &c) const;
  virtual std::optional<Dimension> get_maximum_size(std::shared_ptr<const Component> const &c) const;

  // Whether focus traversal may stop on the component; a component can stay
  // focusable for direct requests while its UI keeps it out of the Tab cycle
  // (an editable combo box hands traversal to its editor, as in Swing).
  virtual bool is_focus_traversable(std::shared_ptr<const Component> const &c) const;

  virtual bool contains(std::shared_ptr<const Component> const &c, int x, int y) const;

  bool contains(std::shared_ptr<const Component> const &c, Point const &p) const {
    return contains(c, p.x, p.y);
  }

protected:
  virtual void paint(Graphics &g, std::shared_ptr<const Component> const &c) const;

  // A listener installed on a component or its model resolves the live
  // delegate through the weakly held component, so an event snapshot taken
  // before a UI reinstall reaches the current UI instead of a destroyed one.
  template<typename UI, typename ComponentT, typename Event>
  static std::function<void(Event &)> forward_to_ui(std::weak_ptr<ComponentT> weak_component, void (UI::*handler)(Event &)) {
    return [weak_component, handler](Event &e) {
      if (auto component = weak_component.lock()) {
        if (auto ui = std::static_pointer_cast<UI>(component->get_component_ui())) {
          std::invoke(handler, ui.get(), e);
        }
      }
    };
  }
};

}
