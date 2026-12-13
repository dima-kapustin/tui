// Exercises the playout buffer: ordering, duplicates, late and far-ahead
// packets, gaps, DTX, sequence wrap and a live target-depth change.
#include <tui++/chat/AudioJitterBuffer.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <vector>

using namespace tui::chat;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

struct TestPacket {
  VoicePacketHeader header;
  std::vector<std::byte> payload;
};

TestPacket make_packet(std::uint32_t sequence, std::uint32_t timestamp,
                       VoicePacketFlags flags = VoicePacketFlags::NONE,
                       std::size_t payload_size = 4) {
  return TestPacket {
      VoicePacketHeader {1, sequence, timestamp, flags, 0},
      std::vector<std::byte>(payload_size, std::byte {0x5A}),
  };
}

VoicePacket view(TestPacket const& packet) {
  return VoicePacket {
      packet.header,
      std::span<std::byte const>(packet.payload),
  };
}

}

void test_AudioJitterBuffer() {
  std::fprintf(stderr,
               "test_AudioJitterBuffer: ordering, gaps, wrap and depth\n");

  auto frame = AudioJitterBuffer::Frame {};

  // In order: playout starts after the target depth and keeps the packet
  // timestamps.
  {
    auto buffer = AudioJitterBuffer {0.02, 3};
    auto p10 = make_packet(10, 0);
    auto p11 = make_packet(11, 960);
    auto p12 = make_packet(12, 1920);
    buffer.insert(view(p10), 0.0);
    buffer.insert(view(p11), 0.0);
    buffer.insert(view(p12), 0.0);
    CHECK(buffer.get_buffered() == 3);

    CHECK(not buffer.read(0.05, frame));
    CHECK(buffer.read(0.061, frame));
    CHECK(frame.sequence == 10);
    CHECK(frame.timestamp == 0);
    CHECK(frame.payload.size() == 4);
    CHECK(not frame.lost);

    CHECK(buffer.read(0.081, frame));
    CHECK(frame.sequence == 11);
    CHECK(frame.timestamp == 960);

    CHECK(buffer.read(0.101, frame));
    CHECK(frame.sequence == 12);
    CHECK(frame.timestamp == 1920);

    CHECK(not buffer.read(0.11, frame));
    CHECK(buffer.get_lost() == 0);
    CHECK(buffer.get_buffered() == 0);

    // With no further packets the playout clock keeps running: the next due
    // frame is a loss, which the caller turns into Opus PLC.
    CHECK(buffer.read(0.121, frame));
    CHECK(frame.lost);
    CHECK(frame.sequence == 13);
    CHECK(frame.timestamp == 2880);
    CHECK(buffer.get_lost() == 1);
  }

  // Out of order: a later packet waits until its sequence is due.
  {
    auto buffer = AudioJitterBuffer {0.02, 3};
    auto p10 = make_packet(10, 0);
    auto p11 = make_packet(11, 960);
    auto p12 = make_packet(12, 1920);
    buffer.insert(view(p10), 0.0);
    buffer.insert(view(p12), 0.0);
    buffer.insert(view(p11), 0.0);

    CHECK(buffer.read(0.061, frame));
    CHECK(frame.sequence == 10);
    CHECK(buffer.read(0.081, frame));
    CHECK(frame.sequence == 11);
    CHECK(buffer.read(0.101, frame));
    CHECK(frame.sequence == 12);
  }

  // A gap is emitted as a lost frame with the expected sender timestamp.
  {
    auto buffer = AudioJitterBuffer {0.02, 3};
    auto p10 = make_packet(10, 0);
    auto p12 = make_packet(12, 1920);
    buffer.insert(view(p10), 0.0);
    buffer.insert(view(p12), 0.0);

    CHECK(buffer.read(0.061, frame));
    CHECK(frame.sequence == 10);
    CHECK(buffer.read(0.081, frame));
    CHECK(frame.lost);
    CHECK(frame.sequence == 11);
    CHECK(frame.timestamp == 960);
    CHECK(frame.payload.empty());
    CHECK(buffer.read(0.101, frame));
    CHECK(not frame.lost);
    CHECK(frame.sequence == 12);
    CHECK(frame.timestamp == 1920);
    CHECK(buffer.get_lost() == 1);
  }

  // A duplicate never reaches the buffer; a packet behind the cursor is late;
  // a packet more than ten seconds ahead is dropped.
  {
    auto buffer = AudioJitterBuffer {0.02, 1};
    auto p10 = make_packet(10, 0);
    buffer.insert(view(p10), 0.0);
    buffer.insert(view(p10), 0.0);
    CHECK(buffer.get_duplicates() == 1);
    CHECK(buffer.get_buffered() == 1);

    CHECK(buffer.read(0.021, frame));
    CHECK(frame.sequence == 10);

    auto p9 = make_packet(9, 0);
    buffer.insert(view(p9), 0.022);
    CHECK(buffer.get_late() == 1);

    auto p1010 = make_packet(1010, 0);
    buffer.insert(view(p1010), 0.022);
    CHECK(buffer.get_dropped() == 1);
  }

  // Sequence wrap: 0xFFFFFFFE -> 0xFFFFFFFF -> 0 -> 1 plays in order.
  {
    auto buffer = AudioJitterBuffer {0.02, 2};
    auto p0 = make_packet(0xFFFFFFFEu, 0);
    auto p1 = make_packet(0xFFFFFFFFu, 960);
    auto p2 = make_packet(0u, 1920);
    auto p3 = make_packet(1u, 2880);
    buffer.insert(view(p0), 0.0);
    buffer.insert(view(p1), 0.0);
    buffer.insert(view(p2), 0.0);
    buffer.insert(view(p3), 0.0);

    CHECK(buffer.read(0.041, frame));
    CHECK(frame.sequence == 0xFFFFFFFEu);
    CHECK(buffer.read(0.061, frame));
    CHECK(frame.sequence == 0xFFFFFFFFu);
    CHECK(buffer.read(0.081, frame));
    CHECK(frame.sequence == 0u);
    CHECK(buffer.read(0.101, frame));
    CHECK(frame.sequence == 1u);
  }

  // DTX: an empty payload with the flag is a real frame, not a loss.
  {
    auto buffer = AudioJitterBuffer {0.02, 1};
    auto dtx = make_packet(3, 480, VoicePacketFlags::DTX, 0);
    buffer.insert(view(dtx), 0.0);
    CHECK(buffer.read(0.021, frame));
    CHECK(not frame.lost);
    CHECK(frame.sequence == 3);
    CHECK(frame.timestamp == 480);
    CHECK(frame.payload.empty());
    CHECK(has_flag(frame.flags, VoicePacketFlags::DTX));
    CHECK(buffer.get_lost() == 0);
  }

  // A live depth change moves the next due time; reset() re-anchors the next
  // insert.
  {
    auto buffer = AudioJitterBuffer {0.02, 3};
    auto p5 = make_packet(5, 0);
    buffer.insert(view(p5), 0.0);
    buffer.set_target_frames(5);
    CHECK(buffer.get_target_frames() == 5);
    CHECK(not buffer.read(0.09, frame));
    CHECK(buffer.read(0.101, frame));
    CHECK(frame.sequence == 5);

    buffer.reset();
    CHECK(buffer.get_buffered() == 0);
    CHECK(buffer.get_lost() == 0);

    auto p100 = make_packet(100, 0);
    buffer.insert(view(p100), 1.0);
    CHECK(not buffer.read(1.09, frame));
    CHECK(buffer.read(1.101, frame));
    CHECK(frame.sequence == 100);
  }

  // Target zero makes the first frame due immediately.
  {
    auto buffer = AudioJitterBuffer {0.02, 0};
    auto p7 = make_packet(7, 0);
    buffer.insert(view(p7), 0.5);
    CHECK(buffer.read(0.501, frame));
    CHECK(frame.sequence == 7);
  }

  // Adaptive depth: a steady stream leaves the target alone, alternating late
  // arrivals raise it, and steady arrivals again lower it one frame at a time
  // after the hold.
  {
    auto buffer = AudioJitterBuffer {0.02, 3};
    buffer.set_adaptive(true);
    CHECK(buffer.is_adaptive());

    for (auto i = 0; i < 60; ++i) {
      auto const packet =
          make_packet(std::uint32_t(i), std::uint32_t(i) * 960);
      buffer.insert(view(packet), double(i) * 0.02);
    }
    CHECK(buffer.get_target_frames() == 3);
    CHECK(buffer.get_observed_jitter() < 0.001);

    for (auto i = 60; i < 120; ++i) {
      auto const packet =
          make_packet(std::uint32_t(i), std::uint32_t(i) * 960);
      auto const arrival = double(i) * 0.02 + (i % 2 ? 0.01 : 0.0);
      buffer.insert(view(packet), arrival);
    }
    CHECK(buffer.get_observed_jitter() > 0.005);
    CHECK(buffer.get_target_frames() > 3);
    auto const raised = buffer.get_target_frames();

    for (auto i = 120; i < 360; ++i) {
      auto const packet =
          make_packet(std::uint32_t(i), std::uint32_t(i) * 960);
      buffer.insert(view(packet), double(i) * 0.02);
    }
    CHECK(buffer.get_observed_jitter() < 0.001);
    CHECK(buffer.get_target_frames() < raised);
    CHECK(buffer.get_target_frames() >= 3);
  }

  std::fprintf(stderr, "test_AudioJitterBuffer: ok\n");
}
