#pragma once
// Talks to the Apple Mobile Device Service, which carries TCP connections over USB.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "socket.h"

constexpr uint16_t kMuxPort = 27015;

enum class MuxError { None, NoService, NoDevice, Refused, Protocol };
struct MuxDevice {
  uint32_t id;
  std::string udid;
  bool usb;
};
struct MuxResult {
  Socket socket;
  MuxError error;
};

std::vector<uint8_t> mux_message(uint32_t tag, const std::string& plist_body);
std::string mux_connect_body(uint32_t device_id, uint16_t port);
std::vector<MuxDevice> parse_devices(const std::string& plist);
std::optional<int> parse_result(const std::string& plist);

// Connects to a port on the iPhone. An empty udid picks the first USB device.
MuxResult mux_connect(uint16_t mux_port, uint16_t phone_port, const std::string& udid);
