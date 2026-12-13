#include <tui++/chat/UdpSocket.h>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>
#include <system_error>

namespace tui::chat {

namespace {

#if defined(_WIN32)

using socket_handle = SOCKET;
using socket_length = int;
constexpr auto INVALID_HANDLE = INVALID_SOCKET;

void ensure_winsock() {
  static std::once_flag once;
  std::call_once(once, [] {
    WSADATA data{};
    WSAStartup(MAKEWORD(2, 2), &data);
  });
}

#else

using socket_handle = int;
using socket_length = socklen_t;
constexpr auto INVALID_HANDLE = -1;

#endif

std::string last_error() {
#if defined(_WIN32)
  return std::system_category().message(int(WSAGetLastError()));
#else
  return std::generic_category().message(errno);
#endif
}

bool would_block() {
#if defined(_WIN32)
  return WSAGetLastError() == WSAEWOULDBLOCK;
#else
  return errno == EAGAIN or errno == EWOULDBLOCK;
#endif
}

int datagram_length(std::size_t size) {
  return int(std::min<std::size_t>(
      size, std::size_t(std::numeric_limits<int>::max())));
}

}

struct UdpSocket::Impl {
  socket_handle handle = INVALID_HANDLE;
  std::uint16_t local_port = 0;
  sockaddr_in peer{};
  bool peer_set = false;
  std::string error;
};

UdpSocket::UdpSocket() :
    impl(std::make_unique<Impl>()) {
}

UdpSocket::~UdpSocket() { close(); }

bool UdpSocket::open(std::uint16_t port) {
  if (this->impl->handle != INVALID_HANDLE) {
    return true;
  }
#if defined(_WIN32)
  ensure_winsock();
#endif
  auto const handle = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (handle == INVALID_HANDLE) {
    this->impl->error = last_error();
    return false;
  }
  this->impl->handle = handle;

#if defined(_WIN32)
  auto mode = u_long{1};
  if (ioctlsocket(handle, FIONBIO, &mode) != 0) {
    this->impl->error = last_error();
    close();
    return false;
  }
#else
  auto const flags = fcntl(handle, F_GETFL, 0);
  if (flags < 0 or fcntl(handle, F_SETFL, flags | O_NONBLOCK) < 0) {
    this->impl->error = last_error();
    close();
    return false;
  }
#endif

  auto address = sockaddr_in{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons(port);
  if (::bind(handle, reinterpret_cast<sockaddr*>(&address),
             socket_length(sizeof(address))) != 0) {
    this->impl->error = last_error();
    close();
    return false;
  }

  auto length = socket_length(sizeof(address));
  if (::getsockname(handle, reinterpret_cast<sockaddr*>(&address),
                    &length) == 0) {
    this->impl->local_port = ntohs(address.sin_port);
  }
  this->impl->error.clear();
  return true;
}

void UdpSocket::close() {
  if (this->impl->handle != INVALID_HANDLE) {
#if defined(_WIN32)
    ::closesocket(this->impl->handle);
#else
    ::close(this->impl->handle);
#endif
    this->impl->handle = INVALID_HANDLE;
  }
  this->impl->local_port = 0;
  this->impl->peer_set = false;
}

bool UdpSocket::is_open() const {
  return this->impl->handle != INVALID_HANDLE;
}

std::uint16_t UdpSocket::get_local_port() const {
  return this->impl->local_port;
}

std::string UdpSocket::get_error() const {
  return this->impl->error;
}

bool UdpSocket::set_peer(std::string_view host, std::uint16_t port) {
  if (this->impl->handle == INVALID_HANDLE) {
    this->impl->error = "the socket is not open";
    return false;
  }
  auto const host_text = std::string(host);
  auto const port_text = std::to_string(port);

  auto hints = addrinfo{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  hints.ai_protocol = IPPROTO_UDP;
  addrinfo *result = nullptr;
  if (::getaddrinfo(host_text.c_str(), port_text.c_str(), &hints, &result) !=
          0 or
      not result) {
    this->impl->error = "cannot resolve " + host_text;
    if (result) {
      ::freeaddrinfo(result);
    }
    return false;
  }
  if (result->ai_addrlen < sizeof(sockaddr_in) or not result->ai_addr) {
    this->impl->error = "the resolved address is not IPv4";
    ::freeaddrinfo(result);
    return false;
  }
  std::memcpy(&this->impl->peer, result->ai_addr, sizeof(sockaddr_in));
  ::freeaddrinfo(result);
  this->impl->peer_set = true;
  this->impl->error.clear();
  return true;
}

bool UdpSocket::has_peer() const {
  return this->impl->peer_set;
}

std::size_t UdpSocket::send(std::span<std::byte const> datagram) {
  if (this->impl->handle == INVALID_HANDLE) {
    this->impl->error = "the socket is not open";
    return 0;
  }
  if (not this->impl->peer_set) {
    this->impl->error = "the peer is not set";
    return 0;
  }
  auto const result = ::sendto(
      this->impl->handle,
      reinterpret_cast<char const*>(datagram.data()),
      datagram_length(datagram.size()), 0,
      reinterpret_cast<sockaddr const*>(&this->impl->peer),
      socket_length(sizeof(this->impl->peer)));
  if (result < 0) {
    this->impl->error = last_error();
    return 0;
  }
  this->impl->error.clear();
  return std::size_t(result);
}

std::size_t UdpSocket::receive(std::span<std::byte> datagram) {
  if (this->impl->handle == INVALID_HANDLE) {
    this->impl->error = "the socket is not open";
    return 0;
  }
  auto const result = ::recvfrom(
      this->impl->handle, reinterpret_cast<char*>(datagram.data()),
      datagram_length(datagram.size()), 0, nullptr, nullptr);
  if (result < 0) {
    if (would_block()) {
      return 0;
    }
    this->impl->error = last_error();
    return 0;
  }
  this->impl->error.clear();
  return std::size_t(result);
}

}
