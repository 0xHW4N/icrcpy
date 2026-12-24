#include "usbmux.h"

#include <charconv>
#include <cstring>

namespace {
constexpr int kTimeoutMs = 3000;
constexpr uint32_t kMaxReply = 1 << 20;

std::string plist(const std::string& fields) {
  return R"(<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>)"
         "<key>ClientVersionString</key><string>icrcpy</string><key>ProgName</key><string>icrcpy</string>"
         "<key>kLibUSBMuxVersion</key><integer>3</integer>" +
         fields + "</dict></plist>";
}

// The text of the <tag> element that directly follows <key>name</key>.
std::optional<std::string> value_after(const std::string& xml, const std::string& name, const std::string& tag) {
  const std::string key = "<key>" + name + "</key>", open = "<" + tag + ">", close = "</" + tag + ">";
  size_t at = xml.find(key);
  if (at == std::string::npos) return {};
  at = xml.find_first_not_of(" \t\r\n", at + key.size());
  if (at == std::string::npos || xml.compare(at, open.size(), open) != 0) return {};
  at += open.size();
  size_t end = xml.find(close, at);
  if (end == std::string::npos) return {};
  return xml.substr(at, end - at);
}

template <typename T>
std::optional<T> number_after(const std::string& xml, const std::string& name) {
  auto text = value_after(xml, name, "integer");
  T v{};
  if (!text) return {};
  auto [p, ec] = std::from_chars(text->data(), text->data() + text->size(), v);
  if (ec != std::errc{} || p != text->data() + text->size()) return {};
  return v;
}

std::optional<std::string> request(Socket& s, const std::string& body) {
  auto m = mux_message(1, body);
  uint32_t h[4];
  if (!s.write_all(m.data(), m.size()) || !s.read_exact(h, sizeof h) || h[0] < 16 || h[0] > kMaxReply) return {};
  std::string reply(h[0] - 16, '\0');
  if (!s.read_exact(reply.data(), reply.size())) return {};
  return reply;
}
}  // namespace

std::vector<uint8_t> mux_message(uint32_t tag, const std::string& body) {
  const uint32_t h[4] = {static_cast<uint32_t>(body.size()) + 16, 1, 8, tag};
  std::vector<uint8_t> m(sizeof h + body.size());
  std::memcpy(m.data(), h, sizeof h);
  std::memcpy(m.data() + sizeof h, body.data(), body.size());
  return m;
}

std::string mux_connect_body(uint32_t device_id, uint16_t port) {
  const unsigned swapped = ((port & 0xFFu) << 8) | (port >> 8);
  return plist("<key>MessageType</key><string>Connect</string><key>DeviceID</key><integer>" + std::to_string(device_id) +
               "</integer><key>PortNumber</key><integer>" + std::to_string(swapped) + "</integer>");
}

std::vector<MuxDevice> parse_devices(const std::string& xml) {
  // Each device holds one Properties dictionary; that inner dictionary has everything needed.
  std::vector<MuxDevice> found;
  const std::string start = "<key>Properties</key>";
  for (size_t at = xml.find(start); at != std::string::npos; at = xml.find(start, at + 1)) {
    size_t end = xml.find("</dict>", at);
    if (end == std::string::npos) break;
    const std::string part = xml.substr(at, end - at);
    auto id = number_after<uint32_t>(part, "DeviceID");
    auto udid = value_after(part, "SerialNumber", "string");
    auto type = value_after(part, "ConnectionType", "string");
    if (id && udid && type) found.push_back({*id, *udid, *type == "USB"});
  }
  return found;
}

std::optional<int> parse_result(const std::string& xml) { return number_after<int>(xml, "Number"); }

MuxResult mux_connect(uint16_t mux_port, uint16_t phone_port, const std::string& udid) {
  Socket list = Socket::connect_local(mux_port, kTimeoutMs);
  if (!list.valid()) return {{}, MuxError::NoService};
  auto reply = request(list, plist("<key>MessageType</key><string>ListDevices</string>"));
  if (!reply) return {{}, MuxError::Protocol};

  for (const auto& d : parse_devices(*reply)) {
    if (!d.usb || (!udid.empty() && d.udid != udid)) continue;
    Socket s = Socket::connect_local(mux_port, kTimeoutMs);
    if (!s.valid()) return {{}, MuxError::NoService};
    auto answer = request(s, mux_connect_body(d.id, phone_port));
    auto code = answer ? parse_result(*answer) : std::nullopt;
    if (!code) return {{}, MuxError::Protocol};
    if (*code != 0) return {{}, *code == 2 ? MuxError::NoDevice : MuxError::Refused};
    return {std::move(s), MuxError::None};
  }
  return {{}, MuxError::NoDevice};
}
