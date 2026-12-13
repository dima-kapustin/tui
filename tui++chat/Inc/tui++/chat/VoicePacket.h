#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace tui::chat {

// One voice datagram: a 16-byte header in network byte order and one Opus
// frame. The header is serialized field by field; the struct is never sent as
// memory.
inline constexpr std::size_t VOICE_PACKET_HEADER_SIZE = 16;

// A flag bit on a packet. FEC marks a packet that also carries a redundant
// copy of the previous frame; DTX marks silence, whose payload may be empty.
enum class VoicePacketFlags : std::uint16_t {
  NONE = 0,
  FEC = 1u << 0,
  DTX = 1u << 1,
};

constexpr VoicePacketFlags operator|(VoicePacketFlags left,
                                     VoicePacketFlags right) {
  return VoicePacketFlags(std::uint16_t(left) | std::uint16_t(right));
}

constexpr bool has_flag(VoicePacketFlags flags, VoicePacketFlags flag) {
  return (std::uint16_t(flags) & std::uint16_t(flag)) != 0;
}

struct VoicePacketHeader {
  std::uint32_t stream = 0;     // random per call
  std::uint32_t sequence = 0;   // per packet, wraps
  std::uint32_t timestamp = 0;  // 48 kHz capture sample count, wraps
  VoicePacketFlags flags = VoicePacketFlags::NONE;
  std::uint16_t reserved = 0;   // written as 0; ignored on parse
};

static_assert(sizeof(VoicePacketHeader) == VOICE_PACKET_HEADER_SIZE);

// A parsed datagram: the header and a view of its payload. The payload points
// into the datagram the caller parsed, which must outlive the packet.
struct VoicePacket {
  VoicePacketHeader header;
  std::span<std::byte const> payload;
};

// Writes the header and payload into `datagram`; returns the datagram size, or
// 0 when `datagram` cannot hold the whole packet. A short datagram is left
// untouched rather than carrying a partial packet.
std::size_t write_voice_packet(VoicePacket const& packet,
                               std::span<std::byte> datagram);

// Parses a datagram. A packet with an empty payload is valid (DTX); nullopt
// means the datagram is shorter than the header.
std::optional<VoicePacket> parse_voice_packet(
    std::span<std::byte const> datagram);

}
