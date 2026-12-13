#pragma once

#include <tui++/chat/VoicePacket.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace tui::chat {

// Reorders received voice packets into the frames the decoder plays. Playout
// is anchored on the first inserted packet after `target_frames` packet
// periods; the caller passes the clock (the duplex clock in a call, a fake one
// in a test), so the type owns no thread and reads no wall clock.
//
//   - insert() drops a duplicate, counts a sequence older than the playout
//     cursor as late, and drops a packet more than 500 frames ahead so a
//     corrupt sender cannot grow the buffer without bound.
//   - read() emits at most one due frame per call. A sequence missing at the
//     cursor is emitted with lost = true so the caller runs Opus PLC; a DTX
//     packet keeps its empty payload and is not a loss. A lost frame's
//     timestamp is the expected next sender timestamp.
//   - Sequence and timestamp arithmetic is modulo 2^32, so a wrap is handled
//     like any other gap.
//   - set_target_frames() shifts a running playout by the difference; reset()
//     clears the buffer and the counters, and the next insert re-anchors.
class AudioJitterBuffer {
public:
  struct Frame {
    std::uint32_t sequence = 0;
    std::uint32_t timestamp = 0;
    VoicePacketFlags flags = VoicePacketFlags::NONE;
    std::vector<std::byte> payload;
    bool lost = false;
  };

  // frame_seconds is one packet period, clamped to Opus's 2.5..120 ms;
  // target_frames is the playout delay in packets, clamped to 0..500.
  explicit AudioJitterBuffer(double frame_seconds = 0.02,
                             int target_frames = 3);

  void insert(VoicePacket const& packet, double now_seconds);
  bool read(double now_seconds, Frame& frame);
  void reset();

  void set_target_frames(int frames);
  int get_target_frames() const;

  int get_buffered() const;
  int get_late() const;
  int get_duplicates() const;
  int get_lost() const;
  int get_dropped() const;

private:
  struct Entry {
    VoicePacketHeader header;
    std::vector<std::byte> payload;
  };

  // The packet period in seconds, derived from the Opus sample count.
  double frame_duration() const;

  std::uint32_t frame_samples;
  int target_frames;
  bool anchored = false;
  std::uint32_t cursor = 0;
  std::uint32_t next_timestamp = 0;
  double next_due = 0;
  std::vector<Entry> buffer;
  int late = 0;
  int duplicates = 0;
  int lost = 0;
  int dropped = 0;
};

}
