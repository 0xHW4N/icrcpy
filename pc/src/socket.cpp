#include "socket.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>

namespace {
// A local service accepts at once; Windows itself takes 2 s to report a closed port.
constexpr int kConnectMs = 500;

void ensure_winsock() {
  static const int started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data);
  }();
  (void)started;
}
}  // namespace

Socket& Socket::operator=(Socket&& o) noexcept {
  std::swap(handle_, o.handle_);
  return *this;
}

Socket::~Socket() {
  if (valid()) closesocket(handle_);
}

Socket Socket::connect_local(uint16_t port, int timeout_ms) {
  ensure_winsock();
  Socket s(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
  if (!s.valid()) return {};
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  u_long on = 1, off = 0;
  ioctlsocket(s.handle_, FIONBIO, &on);
  if (::connect(s.handle_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
    if (WSAGetLastError() != WSAEWOULDBLOCK) return {};
    WSAPOLLFD p{s.handle_, POLLOUT, 0};
    if (WSAPoll(&p, 1, kConnectMs) != 1 || !(p.revents & POLLOUT) || (p.revents & (POLLERR | POLLHUP))) return {};
  }
  ioctlsocket(s.handle_, FIONBIO, &off);
  BOOL no_delay = TRUE;
  setsockopt(s.handle_, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<char*>(&no_delay), sizeof no_delay);
  s.set_timeout(timeout_ms);
  return s;
}

void Socket::set_timeout(int ms) {
  DWORD t = static_cast<DWORD>(ms);
  setsockopt(handle_, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char*>(&t), sizeof t);
  setsockopt(handle_, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<char*>(&t), sizeof t);
}

bool Socket::read_exact(void* dst, size_t n) {
  for (char* p = static_cast<char*>(dst); n > 0;) {
    int got = recv(handle_, p, static_cast<int>(std::min<size_t>(n, 1 << 30)), 0);
    if (got <= 0) return false;
    p += got;
    n -= static_cast<size_t>(got);
  }
  return true;
}

bool Socket::write_all(const void* src, size_t n) {
  for (const char* p = static_cast<const char*>(src); n > 0;) {
    int sent = send(handle_, p, static_cast<int>(std::min<size_t>(n, 1 << 30)), 0);
    if (sent <= 0) return false;
    p += sent;
    n -= static_cast<size_t>(sent);
  }
  return true;
}

void Socket::shutdown() {
  if (!valid()) return;
  ::shutdown(handle_, SD_BOTH);
  // Later reads fail now, but Windows lets one that is already waiting wait for the other side.
  CancelIoEx(reinterpret_cast<HANDLE>(handle_), nullptr);
}
