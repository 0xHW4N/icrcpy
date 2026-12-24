#pragma once
#include <cstddef>
#include <cstdint>
#include <utility>

// A blocking TCP connection on this PC. shutdown() may be called from another thread.
class Socket {
 public:
  Socket() = default;
  explicit Socket(uintptr_t handle) : handle_(handle) {}
  Socket(Socket&& o) noexcept : handle_(std::exchange(o.handle_, kNone)) {}
  Socket& operator=(Socket&& o) noexcept;
  ~Socket();

  static Socket connect_local(uint16_t port, int timeout_ms);
  bool valid() const { return handle_ != kNone; }
  bool read_exact(void* dst, size_t n);
  bool write_all(const void* src, size_t n);
  void set_timeout(int ms);  // 0 = wait forever
  void shutdown();

 private:
  static constexpr uintptr_t kNone = ~uintptr_t{0};
  uintptr_t handle_ = kNone;
};
