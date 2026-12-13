// Exercises the 16-byte wire format: field order, network byte order,
// truncation and an empty (DTX) payload.
#include <tui++/chat/VoicePacket.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <span>

using namespace tui::chat;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

void test_VoicePacket() {
  std::fprintf(stderr, "test_VoicePacket: header and payload round trip\n");

  CHECK(VOICE_PACKET_HEADER_SIZE == 16);

  auto const payload = std::array {
      std::byte {0x00},
      std::byte {0x7F},
      std::byte {0xFF},
  };
  VoicePacket const packet {
      VoicePacketHeader {
          .stream = 0xDEADBEEFu,
          .sequence = 0x01020304u,
          .timestamp = 0x11223344u,
          .flags = VoicePacketFlags::FEC | VoicePacketFlags::DTX,
          .reserved = 0xABCDu,
      },
      payload,
  };

  auto datagram = std::array<std::byte, 64> {};
  auto const written = write_voice_packet(packet, datagram);
  CHECK(written == VOICE_PACKET_HEADER_SIZE + payload.size());

  // Network byte order: most significant byte first, field by field.
  CHECK(datagram[0] == std::byte {0xDE});
  CHECK(datagram[3] == std::byte {0xEF});
  CHECK(datagram[4] == std::byte {0x01});
  CHECK(datagram[7] == std::byte {0x04});
  CHECK(datagram[8] == std::byte {0x11});
  CHECK(datagram[11] == std::byte {0x44});
  CHECK(datagram[12] == std::byte {0x00});
  CHECK(datagram[13] == std::byte {0x03});
  CHECK(datagram[14] == std::byte {0xAB});
  CHECK(datagram[15] == std::byte {0xCD});
  CHECK(datagram[16] == std::byte {0x00});

  auto const parsed = parse_voice_packet(std::span(datagram).first(written));
  CHECK(parsed.has_value());
  CHECK(parsed->header.stream == packet.header.stream);
  CHECK(parsed->header.sequence == packet.header.sequence);
  CHECK(parsed->header.timestamp == packet.header.timestamp);
  CHECK(parsed->header.reserved == packet.header.reserved);
  CHECK(has_flag(parsed->header.flags, VoicePacketFlags::FEC));
  CHECK(has_flag(parsed->header.flags, VoicePacketFlags::DTX));
  CHECK(std::ranges::equal(parsed->payload, payload));

  // A header with no payload is a valid packet (DTX).
  auto header_only = std::array<std::byte, VOICE_PACKET_HEADER_SIZE> {};
  CHECK(write_voice_packet(VoicePacket {packet.header, {}}, header_only) ==
        VOICE_PACKET_HEADER_SIZE);
  auto const parsed_empty = parse_voice_packet(header_only);
  CHECK(parsed_empty.has_value());
  CHECK(parsed_empty->payload.empty());
  CHECK(parsed_empty->header.sequence == packet.header.sequence);

  // A short datagram fails before writing anything.
  auto short_datagram = std::array<std::byte, 18> {};
  short_datagram.fill(std::byte {0xAA});
  CHECK(write_voice_packet(packet, short_datagram) == 0);
  for (auto const value : short_datagram) {
    CHECK(value == std::byte {0xAA});
  }

  CHECK(not parse_voice_packet(
                 std::span(datagram).first(VOICE_PACKET_HEADER_SIZE - 1))
                 .has_value());

  std::fprintf(stderr, "test_VoicePacket: ok\n");
}
