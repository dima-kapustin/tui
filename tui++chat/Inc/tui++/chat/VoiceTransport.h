#pragma once

#include <cstddef>
#include <span>

namespace tui::chat {

// The datagram seam VoiceSession pumps: one peer, non-blocking. UdpSocket is
// the LAN implementation; a test supplies a fake one.
class VoiceTransport {
public:
  virtual ~VoiceTransport() = default;

  // Sends one datagram; returns the bytes sent, or 0 when the transport is
  // closed or the send failed.
  virtual std::size_t send(std::span<std::byte const> datagram) = 0;

  // Copies one waiting datagram; returns its size, or 0 when none is waiting.
  virtual std::size_t receive(std::span<std::byte> datagram) = 0;
};

}
