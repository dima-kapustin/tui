#pragma once

#include <tui++/Color.h>
#include <tui++/Rectangle.h>
#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>

#include <cstddef>
#include <functional>
#include <memory>

namespace tui {
class KeyEvent;
class Tree;
class Window;
}

namespace tui::laf {

// The look and feel of a Tree: the background, the guide lines, the handles,
// the selected row and the cell renderer's rows, plus the interactions -- the
// mouse press and click that select, toggle and focus, the focus repaint and
// the keyboard navigation, expansion and editing keys. The tree keeps its
// model, selection model, flattened rows and geometry.
class TreeUI: public ComponentUI {
  class KeyForwarder;

  Tree *tree = nullptr;
  MousePressedListener mouse_pressed_listener = std::bind(&TreeUI::mouse_pressed, this, std::placeholders::_1);
  MouseClickedListener mouse_clicked_listener = std::bind(&TreeUI::mouse_clicked, this, std::placeholders::_1);
  std::function<void(FocusEvent &)> focus_listener = std::bind(&TreeUI::focus_changed, this, std::placeholders::_1);
  std::shared_ptr<KeyForwarder> key_forwarder;
  std::weak_ptr<Window> key_window;

public:
  virtual ~TreeUI() override;

  void install_ui(std::shared_ptr<Component> const &c) override;
  void uninstall_ui(std::shared_ptr<Component> const &c) override;

  // Attaches the window key forwarder when the tree becomes displayable, or
  // when the look-and-feel is installed while the tree already has a window.
  void attach_to_window();
  void detach_from_window();

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override;
  virtual void paint_row(Graphics &g, Tree const &tree, size_t row, Rectangle const &bounds, bool selected) const;

  // The selection follows the keyboard focus: the focused pair while the tree
  // owns it, the quieter inactive pair while another component does.
  Color selection_background(Tree const &tree) const;
  Color selection_foreground(Tree const &tree) const;

private:
  void mouse_pressed(MousePressEvent &e);
  void mouse_clicked(MouseClickEvent &e);
  void focus_changed(FocusEvent &e);
  void key_pressed(KeyEvent &e);
  void move_selection(int delta);
  void toggle_row(size_t row);
  bool handle_hit(int x, int y, size_t row) const;
};

}
