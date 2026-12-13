#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace tui {
class AudioDuplex;
}

namespace tui::chat {

class VoiceTransport;

// One side of a 1:1 call: captures from an open AudioDuplex, encodes a frame
// per tick, sends it through the transport, and plays what comes back through
// the jitter buffer and decoder.
//
//   - The session references the duplex and the transport; both must outlive
//     it. It does not open or start the device and owns no thread: tick() is
//     called on the event-dispatch thread by the app's Timer.
//   - tick(now) encodes every complete captured frame (stamping the packet
//     with the local stream id, a sequence and a u32 48 kHz timestamp), then
//     drains up to 32 received datagrams, then decodes every playout frame due
//     by `now`. A lost frame runs PLC; a short DTX payload decodes to silence.
//   - The first accepted packet locks the remote stream; packets from any
//     other stream are ignored. The local stream id is random per session.
//   - get_error() carries the last send, receive or decode failure, not the
//     session's construction state (is_valid()).
class VoiceSession {
public:
  VoiceSession(tui::AudioDuplex& audio, VoiceTransport& transport,
               int channels = 1, int frame_samples = 960);
  ~VoiceSession();

  VoiceSession(VoiceSession const&) = delete;
  VoiceSession& operator=(VoiceSession const&) = delete;

  bool is_valid() const;
  std::string get_error() const;

  std::uint32_t get_stream_id() const;
  bool has_remote_stream() const;
  std::uint32_t get_remote_stream() const;

  void tick(double now_seconds);

  std::uint64_t get_packets_sent() const;
  std::uint64_t get_packets_received() const;
  std::uint64_t get_frames_lost() const;

  struct Impl;

private:
  void pump_capture();
  void receive(double now_seconds);
  void play(double now_seconds);

  std::unique_ptr<Impl> impl;
};

}
