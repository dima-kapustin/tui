#include <tui++/chat/VoicePacket.h>

#include <algorithm>

namespace tui::chat {

namespace {

std::uint16_t read_u16(std::span<std::byte const> bytes, std::size_t offset) {
  auto const high = std::to_integer<std::uint16_t>(bytes[offset]);
  auto const low = std::to_integer<std::uint16_t>(bytes[offset + 1]);
  return std::uint16_t((high << 8) | low);
}

std::uint32_t read_u32(std::span<std::byte const> bytes, std::size_t offset) {
  return (std::uint32_t(std::to_integer<unsigned>(bytes[offset])) << 24) |
         (std::uint32_t(std::to_integer<unsigned>(bytes[offset + 1])) << 16) |
         (std::uint32_t(std::to_integer<unsigned>(bytes[offset + 2])) << 8) |
         std::uint32_t(std::to_integer<unsigned>(bytes[offset + 3]));
}

void write_u16(std::span<std::byte> bytes, std::size_t offset,
               std::uint16_t value) {
  bytes[offset] = static_cast<std::byte>((value >> 8) & 0xFF);
  bytes[offset + 1] = static_cast<std::byte>(value & 0xFF);
}

void write_u32(std::span<std::byte> bytes, std::size_t offset,
               std::uint32_t value) {
  bytes[offset] = static_cast<std::byte>((value >> 24) & 0xFF);
  bytes[offset + 1] = static_cast<std::byte>((value >> 16) & 0xFF);
  bytes[offset + 2] = static_cast<std::byte>((value >> 8) & 0xFF);
  bytes[offset + 3] = static_cast<std::byte>(value & 0xFF);
}

}

std::size_t write_voice_packet(VoicePacket const& packet,
                               std::span<std::byte> datagram) {
  auto const size = VOICE_PACKET_HEADER_SIZE + packet.payload.size();
  if (datagram.size() < size) {
    return 0;
  }
  write_u32(datagram, 0, packet.header.stream);
  write_u32(datagram, 4, packet.header.sequence);
  write_u32(datagram, 8, packet.header.timestamp);
  write_u16(datagram, 12, std::uint16_t(packet.header.flags));
  write_u16(datagram, 14, packet.header.reserved);
  std::ranges::copy(packet.payload,
                    datagram.begin() + VOICE_PACKET_HEADER_SIZE);
  return size;
}

std::optional<VoicePacket> parse_voice_packet(
    std::span<std::byte const> datagram) {
  if (datagram.size() < VOICE_PACKET_HEADER_SIZE) {
    return std::nullopt;
  }
  return VoicePacket {
      VoicePacketHeader {
          .stream = read_u32(datagram, 0),
          .sequence = read_u32(datagram, 4),
          .timestamp = read_u32(datagram, 8),
          .flags = VoicePacketFlags(read_u16(datagram, 12)),
          .reserved = read_u16(datagram, 14),
      },
      datagram.subspan(VOICE_PACKET_HEADER_SIZE),
  };
}

}
