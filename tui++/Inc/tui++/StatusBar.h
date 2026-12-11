#pragma once

// StatusBar - a one-row status line with three text slots: the start slot at
// the left edge, the center slot in the middle and the end slot at the right
// edge. Text that does not fit is cut with an ellipsis; the bar never paints
// past its own width.
//
// The center slot can carry a transient message: set_message replaces the
// persistent center text with a severity color and starts the bar's own timer;
// when the timeout elapses (or clear_message is called) the center text comes
// back. A non-positive timeout keeps the message until it is replaced or
// cleared.
//
// Theme keys: StatusBar.BackgroundColor / ForegroundColor are the bar's face;
// StatusBar.InfoForegroundColor / WarnForegroundColor / ErrorForegroundColor
// color the message for its severity.

#include <tui++/Component.h>
#include <tui++/Timer.h>

#include <array>
#include <chrono>
#include <string>
#include <string_view>

namespace tui {

namespace laf {
class StatusBarUI;
}

class StatusBar: public Component {
  using base = Component;

public:
  enum class Slot {
    START,
    CENTER,
    END,
  };

  enum class Severity {
    INFO,
    WARN,
    ERROR,
  };

  // The lifetime of a message when set_message takes the default.
  constexpr static std::chrono::milliseconds DEFAULT_MESSAGE_TIMEOUT { 3000 };

  // Replaces a slot's persistent text. Line breaks and tabs are folded to
  // spaces: a one-row bar cannot show them.
  void set_text(Slot slot, std::string_view text);

  std::string const& get_text(Slot slot) const;

  // Shows `text` in the center slot in the severity color. The latest call
  // replaces the previous message and restarts the timer; an empty text is the
  // same as clear_message().
  void set_message(std::string_view text, Severity severity = Severity::INFO,
                   std::chrono::milliseconds timeout = DEFAULT_MESSAGE_TIMEOUT);

  // Stops the timer and restores the persistent center text.
  void clear_message();

  bool has_message() const {
    return not this->message.empty();
  }

  Severity get_severity() const {
    return this->severity;
  }

  std::string const& get_message() const {
    return this->message;
  }

protected:
  StatusBar();

  std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class laf::StatusBarUI;

  std::string& slot_text(Slot slot) {
    return this->texts[static_cast<std::size_t>(slot)];
  }

  std::string const& slot_text(Slot slot) const {
    return this->texts[static_cast<std::size_t>(slot)];
  }

  // The center slot as painted: the transient message while one is active,
  // the persistent center text otherwise.
  std::string const& visible_center_text() const {
    return this->has_message() ? this->message : this->texts[static_cast<std::size_t>(Slot::CENTER)];
  }

  std::array<std::string, 3> texts;
  std::string message;
  Severity severity = Severity::INFO;
  Timer message_timer { std::chrono::milliseconds::zero(), [this] {
                         clear_message();
                       } };
};

}
