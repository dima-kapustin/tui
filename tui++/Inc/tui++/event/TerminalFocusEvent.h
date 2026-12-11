#pragma once

#include <tui++/event/ComponentEvent.h>

namespace tui {

// A terminal window focus report: the whole terminal gained (`focused`) or
// lost the OS focus, as reported by the DECSET 1004 sequences `ESC[I` and
// `ESC[O`. The source is the focused window; the same state is available
// without listening through Screen::is_terminal_focused.
class TerminalFocusEvent: public ComponentEvent {
public:
  TerminalFocusEvent(std::shared_ptr<Component> const &source, bool focused) :
      ComponentEvent(source, event_id_v<EventType::TERMINAL_FOCUS>), focused(focused) {
  }

  bool focused;
};

}
