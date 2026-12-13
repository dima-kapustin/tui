#pragma once

#include <tui++/chat/VoiceTransport.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace tui::chat {

// One non-blocking IPv4 UDP endpoint for a 1:1 call. open(port) binds a local
// port (0 picks an ephemeral one); set_peer() resolves the remote once.
//
//   - send() and receive() never block; receive() returns 0 when no datagram
//     is waiting, and a datagram larger than the span is truncated.
//   - The socket is IPv4-only on purpose: the peer is resolved once and every
//     datagram goes to that address, which keeps the transport seam small
//     enough to fake in a test.
//   - The type takes no lock and is not thread-safe; the event-dispatch thread
//     is its only caller.
class UdpSocket : public VoiceTransport {
public:
  UdpSocket();
  ~UdpSocket() override;

  UdpSocket(UdpSocket const &) = delete;
  UdpSocket &operator=(UdpSocket const &) = delete;

  bool open(std::uint16_t port = 0);
  void close();
  bool is_open() const;
  std::uint16_t get_local_port() const;
  std::string get_error() const;

  bool set_peer(std::string_view host, std::uint16_t port);
  bool has_peer() const;

  std::size_t send(std::span<std::byte const> datagram) override;
  std::size_t receive(std::span<std::byte> datagram) override;

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
