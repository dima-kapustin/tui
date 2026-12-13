// Exercises the call pump without a device: a fake transport feeds real Opus
// packets into the session, which decodes them through the jitter buffer, and
// a closed duplex simply drops the playback write.
#include <tui++/chat/OpusEncoder.h>
#include <tui++/chat/VoicePacket.h>
#include <tui++/chat/VoiceSession.h>
#include <tui++/chat/VoiceTransport.h>

#include <tui++/audio/AudioDuplex.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

using namespace tui;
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

class FakeTransport : public VoiceTransport {
public:
  std::size_t send(std::span<std::byte const> datagram) override {
    this->sent.emplace_back(datagram.begin(), datagram.end());
    return datagram.size();
  }

  std::size_t receive(std::span<std::byte> datagram) override {
    if (this->incoming.empty()) {
      return 0;
    }
    auto const &front = this->incoming.front();
    auto const size = std::min(front.size(), datagram.size());
    std::copy_n(front.begin(), size, datagram.begin());
    this->incoming.erase(this->incoming.begin());
    return size;
  }

  void push(std::vector<std::byte> datagram) {
    this->incoming.push_back(std::move(datagram));
  }

  std::vector<std::vector<std::byte>> sent;
  std::vector<std::vector<std::byte>> incoming;
};

// One real Opus frame, used as the payload of every injected packet: the
// session's decoder needs a packet it can actually decode.
std::vector<std::byte> make_payload() {
  auto encoder = OpusEncoder {1, 960, OpusApplication::VOICE};
  CHECK(encoder.is_valid());
  auto pcm = std::array<float, 960> {};
  auto const step = 2.0 * std::numbers::pi * 440.0 / 48000.0;
  for (auto i = std::size_t {0}; i < pcm.size(); ++i) {
    pcm[i] = float(0.1 * std::sin(step * double(i)));
  }
  auto packet = std::array<std::byte, 4000> {};
  auto const encoded = encoder.encode(pcm, packet);
  CHECK(encoded > 0);
  return {packet.begin(), packet.begin() + encoded};
}

std::vector<std::byte> make_datagram(std::uint32_t stream,
                                     std::uint32_t sequence,
                                     std::uint32_t timestamp,
                                     VoicePacketFlags flags,
                                     std::span<std::byte const> payload) {
  auto datagram = std::vector<std::byte>(VOICE_PACKET_HEADER_SIZE +
                                         payload.size());
  auto const written = write_voice_packet(
      VoicePacket {
          VoicePacketHeader {
              .stream = stream,
              .sequence = sequence,
              .timestamp = timestamp,
              .flags = flags,
              .reserved = 0,
          },
          payload,
      },
      datagram);
  CHECK(written == datagram.size());
  return datagram;
}

}

void test_VoiceSession() {
  std::fprintf(stderr, "test_VoiceSession: receive, jitter and stream lock\n");

  auto const payload = make_payload();
  auto audio = AudioDuplex {};
  auto transport = FakeTransport {};
  auto session = VoiceSession {audio, transport};
  CHECK(session.is_valid());
  CHECK(not session.has_remote_stream());
  CHECK(session.get_packets_sent() == 0);
  CHECK(session.get_packets_received() == 0);

  auto const stream = session.get_stream_id();
  transport.push(make_datagram(stream, 10, 0, VoicePacketFlags::NONE,
                               payload));
  transport.push(make_datagram(stream, 11, 960, VoicePacketFlags::NONE,
                               payload));
  transport.push(make_datagram(stream, 12, 1920, VoicePacketFlags::NONE,
                               payload));

  session.tick(0.0);
  CHECK(session.has_remote_stream());
  CHECK(session.get_remote_stream() == stream);
  CHECK(session.get_packets_received() == 3);
  CHECK(session.get_frames_lost() == 0);

  session.tick(0.061);
  session.tick(0.081);
  session.tick(0.101);
  CHECK(session.get_packets_received() == 3);
  CHECK(session.get_frames_lost() == 0);

  // Sequence 13 arrives before its playout time, so it still fits; a foreign
  // stream is ignored and a datagram shorter than the header is reported, not
  // inserted. This tick is before the next playout frame is due.
  transport.push(make_datagram(stream, 13, 2880, VoicePacketFlags::NONE,
                               payload));
  transport.push(make_datagram(stream + 1, 40, 2880, VoicePacketFlags::NONE,
                               payload));
  transport.push(std::vector<std::byte>(3, std::byte {0}));
  session.tick(0.111);
  CHECK(session.get_packets_received() == 4);
  CHECK(not session.get_error().empty());

  // Sequence 15 never arrives: the playout runs PLC for it, and sequence 16
  // still plays on time.
  transport.push(make_datagram(stream, 14, 3840, VoicePacketFlags::NONE,
                               payload));
  transport.push(make_datagram(stream, 16, 5760, VoicePacketFlags::NONE,
                               payload));
  session.tick(0.141);
  session.tick(0.161);
  session.tick(0.181);
  CHECK(session.get_frames_lost() == 1);
  CHECK(session.get_packets_received() == 6);

  // Invalid frame parameters leave the session invalid with an explanation.
  auto invalid = VoiceSession {audio, transport, 3, 960};
  CHECK(not invalid.is_valid());
  CHECK(not invalid.get_error().empty());

  std::fprintf(stderr, "test_VoiceSession: ok\n");
}
