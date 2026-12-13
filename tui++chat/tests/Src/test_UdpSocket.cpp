// Exercises the non-blocking UDP endpoint on loopback: two sockets exchange a
// datagram in each direction, and an unopened socket refuses every call.
#include <tui++/chat/UdpSocket.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <thread>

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

std::size_t receive_until(UdpSocket &socket, std::span<std::byte> datagram) {
  auto received = std::size_t{0};
  for (auto attempt = 0; attempt < 100 and received == 0; ++attempt) {
    received = socket.receive(datagram);
    if (received == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
  return received;
}

}

void test_UdpSocket() {
  std::fprintf(stderr, "test_UdpSocket: loopback exchange and defaults\n");

  UdpSocket none;
  CHECK(not none.is_open());
  CHECK(not none.has_peer());
  CHECK(none.get_local_port() == 0);
  CHECK(none.send({}) == 0);
  CHECK(none.receive({}) == 0);
  CHECK(not none.set_peer("127.0.0.1", 9));

  UdpSocket first;
  CHECK(first.open(0));
  CHECK(first.is_open());
  CHECK(first.get_local_port() != 0);
  CHECK(not first.has_peer());
  CHECK(first.open(0));
  CHECK(first.get_local_port() != 0);

  UdpSocket second;
  CHECK(second.open(0));
  CHECK(second.get_local_port() != 0);

  CHECK(second.set_peer("127.0.0.1", first.get_local_port()));
  CHECK(second.has_peer());
  CHECK(first.set_peer("127.0.0.1", second.get_local_port()));

  auto const outbound = std::array {
      std::byte {0x01},
      std::byte {0x02},
      std::byte {0x03},
      std::byte {0x7F},
  };
  CHECK(second.send(outbound) == outbound.size());

  auto incoming = std::array<std::byte, 64> {};
  auto const received = receive_until(first, incoming);
  CHECK(received == outbound.size());
  CHECK(std::ranges::equal(std::span(incoming).first(received), outbound));

  auto const reply = std::array {std::byte {0x42}, std::byte {0x24}};
  CHECK(first.send(reply) == reply.size());
  auto const replied = receive_until(second, incoming);
  CHECK(replied == reply.size());
  CHECK(std::ranges::equal(std::span(incoming).first(replied), reply));

  // No datagram is waiting: receive() stays non-blocking and reports zero.
  CHECK(first.receive(incoming) == 0);

  first.close();
  second.close();
  CHECK(not first.is_open());
  CHECK(not second.is_open());
  CHECK(first.send(outbound) == 0);
  CHECK(not first.get_error().empty());

  std::fprintf(stderr, "test_UdpSocket: ok\n");
}
