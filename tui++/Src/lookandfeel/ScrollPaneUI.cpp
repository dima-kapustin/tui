#include <tui++/lookandfeel/ScrollPaneUI.h>

#include <tui++/ScrollPane.h>

namespace tui::laf {

void ScrollPaneUI::install_ui(std::shared_ptr<Component> const &c) {
  ComponentUI::install_ui(c);
  this->pane = static_cast<ScrollPane *>(c.get());
  this->mouse_wheel_listener = forward_to_ui<ScrollPaneUI>(std::weak_ptr<Component> { c }, &ScrollPaneUI::mouse_wheeled);
  this->pane->add_listener(this->mouse_wheel_listener);
}

void ScrollPaneUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  if (this->pane) {
    this->pane->remove_listener(this->mouse_wheel_listener);
  }
  this->pane = nullptr;
  this->mouse_wheel_listener = { };
  ComponentUI::uninstall_ui(c);
}

void ScrollPaneUI::mouse_wheeled(MouseWheelEvent &e) {
  if (this->pane and this->pane->scroll_on_wheel(e)) {
    e.consume();
  }
}

}
