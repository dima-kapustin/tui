#pragma once

// BusyIndicator - a one-row activity line: the current frame followed by a
// label. It owns its timer, cycles the frames while running and stops the
// timer when it is told to stop; the host needs no external timer or tick.
//
// The frames are copied at construction, so the caller's views may die. The
// component paints no face of its own: the frame and label use the component's
// (inherited) foreground over whatever background the parent painted.

#include <tui++/Component.h>
#include <tui++/Timer.h>

#include <chrono>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

namespace laf {
class BusyIndicatorUI;
}

class BusyIndicator: public Component {
  using base = Component;

public:
  // Starts or stops the frame cycle. Starting resets to the first frame and
  // restarts the interval; stopping cancels the timer but keeps the frame.
  void set_running(bool running);

  bool is_running() const {
    return this->running;
  }

  void set_label(std::string_view label);

  // The period between frame changes (the default is 100 ms). A change while
  // running restarts the cycle from now.
  void set_frame_interval(std::chrono::milliseconds interval);

protected:
  BusyIndicator(std::string_view label, std::span<std::string_view const> frames);

  std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class laf::BusyIndicatorUI;

  void tick();

  std::string label;
  std::vector<std::string> frames;
  std::size_t frame_index = 0;
  std::chrono::milliseconds frame_interval { 100 };
  bool running = false;
  Timer timer { std::chrono::milliseconds::zero(), [this] {
                 tick();
               } };
};

}
