#include <winsock2.h>

#include <doctest/doctest.h>

#include <chrono>
#include <future>
#include <thread>

#include "socket.h"

TEST_CASE("shutdown ends a read even if the other side never closes") {
  using namespace std::chrono_literals;
  Socket::connect_local(9, 100);  // starts Winsock
  const SOCKET server = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int size = sizeof a;
  REQUIRE(bind(server, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0);
  REQUIRE(listen(server, 1) == 0);
  REQUIRE(getsockname(server, reinterpret_cast<sockaddr*>(&a), &size) == 0);
  Socket s = Socket::connect_local(ntohs(a.sin_port), 0);
  REQUIRE(s.valid());
  const SOCKET peer = accept(server, nullptr, nullptr);
  auto read = std::async(std::launch::async, [&] {
    char c;
    return s.read_exact(&c, 1);
  });
  std::this_thread::sleep_for(100ms);
  s.shutdown();
  CHECK(read.wait_for(1s) == std::future_status::ready);
  closesocket(peer);  // lets go of the reader in any case
  closesocket(server);
  CHECK_FALSE(read.get());
}
