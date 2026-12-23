#include <tui++/video/VideoViewUI.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/video/VideoView.h>

namespace tui::laf {

void VideoViewUI::key_pressed(KeyEvent &e) {
  auto *view = static_cast<VideoView *>(this->view);
  if (not view) {
    return;
  }
  switch (e.get_key_code()) {
  case KeyEvent::VK_SPACE:
    view->toggle_pause();
    break;
  case KeyEvent::VK_LEFT:
    view->seek(view->get_position() - 5);
    break;
  case KeyEvent::VK_RIGHT:
    view->seek(view->get_position() + 5);
    break;
  case KeyEvent::VK_HOME:
    view->seek(0);
    break;
  case KeyEvent::VK_L:
    view->set_looping(not view->is_looping());
    break;
  default:
    ImageViewUI::key_pressed(e);
    return;
  }
  e.consume();
}

}
