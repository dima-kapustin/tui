#pragma once

#include <tui++/audio/AudioDuplex.h>
#include <tui++/chat/UdpSocket.h>

#include <cstdint>
#include <memory>
#include <string>

namespace tui {
class CheckBox;
class ComboBox;
class Frame;
class SignalWave;
class StatusBar;
class TextField;
class Timer;
class ToggleButton;
}

namespace tui::chat {
class VoiceSession;
}

namespace app {

// The tui++voice window: a peer field, a Call toggle and a mute box over the
// input level and a status line with the local port and the packet counters.
// The app owns the duplex device, the UDP socket and the session; the session
// references the first two, so it is destroyed first.
class VoiceApp {
public:
  ~VoiceApp();

  static std::shared_ptr<VoiceApp> build();

  std::shared_ptr<tui::Frame> get_frame() const {
    return this->frame;
  }

  void set_peer_text(std::string const &text);
  void set_local_port(std::uint16_t port);

private:
  VoiceApp();

  void build_ui();
  void toggle_call();
  void start_call();
  void end_call();
  void set_call_state(bool in_call);
  void tick();

  bool parse_peer(std::string &host, std::uint16_t &port) const;
  void show_error(std::string const &text);

  std::shared_ptr<tui::Frame> frame;
  std::shared_ptr<tui::TextField> peer;
  std::shared_ptr<tui::ComboBox> input_device;
  std::shared_ptr<tui::ComboBox> output_device;
  std::shared_ptr<tui::ToggleButton> call_button;
  std::shared_ptr<tui::CheckBox> mute_box;
  std::shared_ptr<tui::SignalWave> signal;
  std::shared_ptr<tui::StatusBar> status;
  std::unique_ptr<tui::Timer> timer;

  tui::AudioDuplex duplex;
  tui::chat::UdpSocket socket;
  std::unique_ptr<tui::chat::VoiceSession> session;

  std::uint16_t bind_port = 0;
  double last_wave_time = -1;
  bool in_call = false;
  bool syncing_call_button = false;
};

}
