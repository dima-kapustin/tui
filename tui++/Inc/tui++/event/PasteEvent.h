#pragma once

#include <tui++/event/ComponentEvent.h>

#include <string>
#include <utility>

namespace tui {

// A completed bracketed paste. The text is data, never keys: a text component
// inserts it through its normal replace path, and the bytes are not
// interpreted as commands. The event owns the block, so a listener may keep it
// after the dispatch.
class PasteEvent: public ComponentEvent {
public:
  PasteEvent(std::shared_ptr<Component> const &source, std::string text) :
      ComponentEvent(source, event_id_v<EventType::PASTE>), text(std::move(text)) {
  }

  std::string text;
};

}
