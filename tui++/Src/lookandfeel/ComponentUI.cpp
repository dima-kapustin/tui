#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/Graphics.h>
#include <tui++/Component.h>

namespace tui::laf {

ComponentUI::~ComponentUI() {
}

void ComponentUI::install_ui(std::shared_ptr<Component> const &c) {
}

void ComponentUI::uninstall_ui(std::shared_ptr<Component> const &c) {
}

void ComponentUI::update(Graphics &g, std::shared_ptr<const Component> const &c) const {
  // The face is in the component's own coordinates: the context it paints
  // through is translated to its origin (Component::paint_children for a
  // child, the screen's get_graphics for a window). The border is painted
  // over the face (Component::paint runs paint_border after this).
  c->paint_background(g, { 0, 0, c->get_width(), c->get_height() });
  paint(g, c);
}

std::optional<Dimension> ComponentUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  return std::nullopt;
}

std::optional<Dimension> ComponentUI::get_minimum_size(std::shared_ptr<const Component> const &c) const {
  return std::nullopt;
}

std::optional<Dimension> ComponentUI::get_maximum_size(std::shared_ptr<const Component> const &c) const {
  return std::nullopt;
}

bool ComponentUI::is_focus_traversable(std::shared_ptr<const Component> const &) const {
  return true;
}

bool ComponentUI::contains(std::shared_ptr<const Component> const &c, int x, int y) const {
  return x >= 0 and x < c->get_width() and y >= 0 and y < c->get_height();
}

void ComponentUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
}

}

